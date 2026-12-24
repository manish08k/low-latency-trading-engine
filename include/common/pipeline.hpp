#pragma once
#include "async_logger.hpp"
#include "book/market_book.hpp"
#include "feed/feed_handler.hpp"
#include "strategy/strategy.hpp"
#include "risk/risk.hpp"
#include "sim_exchange.hpp"
#include <atomic>
#include <memory>
#include <thread>
#include <vector>
namespace ts {
struct Config {
  MmParams mm; RiskLimits risk; LatencyModel latency;
  u16 locate = 1; u64 gap_tsc = 0; const char* log_path = nullptr;
  int cpu[5] = {-1, -1, -1, -1, -1};           // feed, book, gateway, exchange, logger
  bool yield = false;
  std::atomic<bool>* hot = nullptr;            // set while the hot loop runs (allocation audit)
};
struct Trace { u64 read, parsed, book, decision, risk; };
struct Result {
  u64 events = 0, orders = 0, risk_rejects = 0, order_digest = 0, exec_digest = 0, book_hash = 0, log_dropped = 0;
  Position pos; u32 mid2 = 0; int pin_failures = 0; std::vector<Trace> traces;
  double pnl_ticks() const { return pos.pnl2(mid2) / 2.0; }
};

inline Result run_pipeline(const u8* data, size_t size, const Config& c) {
  auto a = std::make_unique<Queue<MarketEvent>>();
  auto b = std::make_unique<Queue<PipeMsg>>(), cq = std::make_unique<Queue<PipeMsg>>();
  auto d = std::make_unique<Queue<ExecReport>>();
  FeedHandler feed(data, size, c.locate);
  auto book = std::make_unique<Book>(1u << 20);
  auto exch = std::make_unique<SimExchange>(c.latency);
  MarketMaker strat(c.mm); RiskChecker risk(c.risk);
  const Spin spin{c.yield};
  auto log = std::make_unique<AsyncLogger>(c.log_path, c.cpu[4], spin);
  Result r; r.traces.resize(feed.count() * 4 + 16); size_t ntr = 0;
  std::atomic<int> ready{0}, pinfail{0}; std::atomic<bool> go{false};
  auto start = [&](int i) { if (!pin(c.cpu[i])) ++pinfail; ++ready; while (!go.load(std::memory_order_acquire)) spin.wait(); };

  std::thread t_feed([&] {
    start(0); MarketEvent e; u64 due = rdtsc();
    for (;;) {
      if (c.gap_tsc) { due += c.gap_tsc; while (rdtsc() < due) spin.wait(); }
      if (!feed.next(e)) break;
      push(*a, e, spin);
    }
    e = {}; e.kind = EvKind::End; e.next_ts = ~0ull; push(*a, e, spin);
  });

  std::thread t_book([&] {
    start(1); MarketEvent e; NullSink ns; Top top{0, 0};
    for (;;) {
      pop(*a, e, spin);
      u64 t_bk = 0;
      auto send = [&](OrderRequest& o) noexcept {
        o.tsc_read = e.tsc_read; o.tsc_parsed = e.tsc_parsed; o.tsc_book = t_bk; o.tsc_decision = rdtsc();
        PipeMsg m{}; m.tag = Tag::Order; m.order = o; push(*b, m, spin);
      };
      if (e.kind != EvKind::End) {
        ++r.events; apply(*book, e, ns); top = {book->best_bid(), book->best_ask()}; t_bk = rdtsc();
        strat.on_market_event(e, top, send);
        if (top.bid && top.ask) r.mid2 = top.bid + top.ask;
      }
      PipeMsg m{}; m.tag = Tag::Tick; m.tick = e; push(*b, m, spin);
      for (ExecReport x;;) {                       // lockstep: wait for the exchange's watermark
        pop(*d, x, spin);
        if (x.type == ExecType::Watermark) break;
        strat.on_exec_report(x);
        r.exec_digest = mix(mix(mix(mix(r.exec_digest, x.id), x.ts), u64(x.type) << 32 | x.px), x.qty);
        log->log(0, {x.ts, x.id, x.px, x.qty, u8(x.type), x.side});
      }
      if (e.kind == EvKind::End) break;
    }
  });

  std::thread t_gw([&] {
    start(2); PipeMsg m;
    for (;;) {
      pop(*b, m, spin);
      if (m.tag == Tag::Order) {
        OrderRequest& o = m.order;
        const Risk v = o.type == ReqType::New ? risk.check(o) : Risk::Ok;
        const u64 t = rdtsc();
        if (v != Risk::Ok) { o.type = ReqType::RiskRejected; ++r.risk_rejects; }
        else { ++r.orders; if (ntr < r.traces.size()) r.traces[ntr++] = {o.tsc_read, o.tsc_parsed, o.tsc_book, o.tsc_decision, t}; }
        r.order_digest = mix(mix(mix(mix(r.order_digest, o.id), o.sim_ts), u64(o.type) << 40 | u64(o.side) << 32 | o.px), o.qty);
        log->log(1, {o.sim_ts, o.id, o.px, o.qty, u8(o.type), u8(v)});
      }
      push(*cq, m, spin);
      if (m.tag == Tag::Tick && m.tick.kind == EvKind::End) break;
    }
  });

  std::thread t_ex([&] {
    start(3); PipeMsg m;
    auto emit = [&](const ExecReport& x) noexcept {
      if (x.type != ExecType::Watermark) log->log(2, {x.ts, x.id, x.px, x.qty, u8(x.type), x.side});
      push(*d, x, spin);
    };
    for (;;) {
      pop(*cq, m, spin);
      if (m.tag == Tag::Order) exch->on_order(m.order, emit);
      else { exch->on_tick(m.tick, emit); if (m.tick.kind == EvKind::End) break; }
    }
  });

  while (ready.load() < 4) spin.wait();
  if (c.hot) c.hot->store(true);
  go.store(true, std::memory_order_release);
  t_feed.join(); t_book.join(); t_gw.join(); t_ex.join();
  if (c.hot) c.hot->store(false);
  log->stop();
  r.log_dropped = log->dropped(); r.pos = strat.pos; r.book_hash = book->state_hash();
  r.pin_failures = pinfail.load(); r.traces.resize(ntr);
  return r;
}
}
