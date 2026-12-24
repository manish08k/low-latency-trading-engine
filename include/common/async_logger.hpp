#pragma once
// One SPSC ring per hot thread; a background thread formats and writes. Full ring => drop and count.
#include "queue/channels.hpp"
#include <atomic>
#include <cstdio>
#include <memory>
#include <thread>
namespace ts {
struct LogRec { u64 sim_ts, id; u32 px, qty; u8 code, aux; };
class AsyncLogger {
 public:
  static constexpr int N = 3;                      // book, gateway, exchange
  AsyncLogger(const char* path, int cpu, Spin spin) : spin_(spin) {
    f_ = path ? std::fopen(path, "w") : nullptr;
    if (f_) std::setvbuf(f_, buf_, _IOFBF, sizeof buf_);
    for (auto& q : q_) q = std::make_unique<Queue<LogRec>>();
    th_ = std::thread([this, cpu] { run(cpu); });
  }
  ~AsyncLogger() { stop(); }
  void log(int ch, const LogRec& r) noexcept { if (!q_[ch]->try_push(r)) dropped_[ch].v++; }
  void stop() {                                    // call after all producers have finished
    if (!th_.joinable()) return;
    done_.store(true, std::memory_order_release); th_.join();
    if (f_) std::fclose(f_);
  }
  u64 dropped() const noexcept { u64 d = 0; for (auto& x : dropped_) d += x.v; return d; }
 private:
  bool drain() {
    bool any = false; LogRec r;
    for (int i = 0; i < N; ++i)
      for (int k = 0; k < 256 && q_[i]->try_pop(r); ++k) {
        any = true;
        if (f_) std::fprintf(f_, "%d,%u,%u,%llu,%llu,%u,%u\n", i, r.code, r.aux,
                             (unsigned long long)r.sim_ts, (unsigned long long)r.id, r.px, r.qty);
      }
    return any;
  }
  void run(int cpu) {
    pin(cpu);
    for (;;) {
      bool stopping = done_.load(std::memory_order_acquire);
      if (!drain()) { if (stopping) break; spin_.wait(); }
    }
  }
  struct alignas(64) Count { u64 v = 0; };
  std::unique_ptr<Queue<LogRec>> q_[N]; Count dropped_[N];
  std::atomic<bool> done_{false}; std::thread th_; std::FILE* f_; Spin spin_; char buf_[1 << 16];
};
}
