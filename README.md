# Mini trading system

```
 ITCH file
    |
 [Feed] --A--> [Book + Strategy] --B--> [Gateway + Risk] --C--> [SimExchange]
                      ^                                              |
                      +-------------------- D: acks/fills -----------+
 Book, Gateway, Exchange --> one log ring each --> [Logger] --> CSV
```
One thread per box, one producer and one consumer per queue.

## Build and run (x86-64 Linux, g++ 13, CMake >= 3.20)
Unzip `trading/` next to `highhxorder-book-main/`, `market-data-handler-main/`, `spsc-bench-main/`
(or set `LOB_DIR`, `FH_DIR`, `SPSC_DIR`). None of the three is modified.
```
cmake -S . -B build && cmake --build build -j && ctest --test-dir build
cd build
./gen_itch thin.itch 600000 1 100 1
./trading thin.itch --log run.csv
./pipeline_bench thin.itch --gap-ns 50000 --cpus 2,3,4,5,6
cmake -S .. -B asan -DSANITIZE=address     # or thread
```
Options: `--locate --latency-ns --jitter-ns --seed --gap-ns --log --cpus --no-pin`.

## Design decisions
- **Messages** are fixed-size and trivially copyable, with integer ticks ($0.01).
- **B and C** carry orders, then the market event, so the exchange sees market data without a fifth queue.
- **Determinism:** after each event the book thread waits for the exchange's watermark up to the next event's ITCH time.
  Latency and rate limits use ITCH time. Jitter keeps FIFO order.
- **Strategy** (CRTP) sends orders only on market events. One quote per side; requote is cancel, then new.
  A rejected price is not resent.
- **Risk** uses the position snapshot carried on each order. Rejects return through C and D.
- **Executions** run as an IOC in the exchange book (price-time priority), then the historical order is reduced
  by what the IOC did not take from it.
- **Feed** uses your `fh::itch` parser, filtered to one stock locate, and also handles your book's `M` message.
- **Logger** is new, on your `SpscQueue`; `async_logger.hpp` formats and allocates on the calling thread.
- **Book** is `BookV2H`.

## Verification
- Book vs your standalone decoder + book (`gen_lob` file): identical state hash.
- Book vs your handler's `BookBuilder` (`gen_itch` file): best bid and ask equal after every event.
- Hand-made 5-event integration test: 8 orders, 2 fills, flat, +100 ticks; two runs give equal digests.
- All 6 CTest tests pass in Release, ASan+UBSan and TSan builds.
- 0 `operator new` calls during the hot loop (does not count direct `malloc`).

## Benchmark method
TSC calibrated against `steady_clock` for 100 ms. Stamps: message read, parsed, book updated, decision, passed risk.
Stored in a preallocated array; the first 10 % is dropped. Samples are orders that passed risk (including cancels).
The feed is paced with `--gap-ns`; if the gap is shorter than the loop time, the numbers measure queueing.

## Results: NOT representative
Shared VM with **1 vCPU**: threads were unpinned and yielded instead of spinning. 2,586 orders, 50 us gap.

| stage (ns) | p50 | p99 | p99.9 |
|---|---:|---:|---:|
| read->parsed | 66 | 372 | 535 |
| parsed->book (includes queue A) | 1229 | 2920 | 29561 |
| book->decision | 59 | 238 | 417 |
| decision->risk (includes queue B) | 693 | 3774 | 4294 |
| tick-to-trade | 2103 | 7029 | 33633 |

p99.9 here rests on about three samples.

## Limitations
- **Pinning and busy-spin on separate cores have not been run.** Benchmark on 6+ isolated physical cores.
- No market impact. Queue position and execution fills are approximations; shadow-book liquidity can drift from history.
- Lockstep means one event in flight, so this is not a throughput benchmark.
- One symbol; prices above $1,310.70 are rejected by the book; order ref 0 is not supported.
- File replay only: your UDP/MoldUDP64 layer is not wired in.
- Synthetic data: PnL says nothing about the strategy. No fees, no realised/unrealised split.
- The independent handler check compares best prices, not quantities or depth.
- `--gap-ns` pacing and log line order across threads are not deterministic; orders and fills are.
- On `thin.itch`, all risk rejects come from the 1,000 orders per simulated second limit.
