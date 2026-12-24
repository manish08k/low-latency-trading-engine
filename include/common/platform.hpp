#pragma once
#include "messages.hpp"
#include <x86intrin.h>
#include <pthread.h>
#include <sched.h>
#include <chrono>
namespace ts {
inline u64 rdtsc() noexcept { _mm_lfence(); return __rdtsc(); }
inline double tsc_per_ns() {                       // startup only; assumes invariant TSC
  using clk = std::chrono::steady_clock;
  auto t0 = clk::now(); u64 c0 = rdtsc();
  while (clk::now() - t0 < std::chrono::milliseconds(100)) {}
  auto t1 = clk::now(); u64 c1 = rdtsc();
  return double(c1 - c0) / double(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
}
inline bool pin(int cpu) noexcept {
  if (cpu < 0) return true;
  cpu_set_t s; CPU_ZERO(&s); CPU_SET(cpu, &s);
  return pthread_setaffinity_np(pthread_self(), sizeof s, &s) == 0;
}
}
