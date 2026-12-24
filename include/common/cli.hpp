#pragma once
#include "pipeline.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace ts {
inline std::vector<u8> read_file(const char* path) {
  std::FILE* f = std::fopen(path, "rb"); if (!f) { std::perror(path); std::exit(1); }
  std::vector<u8> d; u8 buf[1 << 16];
  for (size_t n; (n = std::fread(buf, 1, sizeof buf, f));) d.insert(d.end(), buf, buf + n);
  std::fclose(f); return d;
}
// --locate N --latency-ns N --jitter-ns N --seed N --gap-ns N --log FILE --cpus a,b,c,d,e --no-pin
inline Config parse_args(int argc, char** argv, u64 default_gap_ns) {
  Config c; u64 gap = default_gap_ns; const unsigned n = std::thread::hardware_concurrency();
  if (n >= 6) for (int i = 0; i < 5; ++i) c.cpu[i] = i + 1;
  c.yield = n < 5;
  for (int i = 2; i < argc; ++i) {
    const char* k = argv[i]; auto val = [&] { if (i + 1 >= argc) { std::fprintf(stderr, "missing value for %s\n", k); std::exit(2); } return argv[++i]; };
    if (!std::strcmp(k, "--locate")) c.locate = u16(std::atoi(val()));
    else if (!std::strcmp(k, "--latency-ns")) c.latency.fixed_ns = std::strtoull(val(), nullptr, 10);
    else if (!std::strcmp(k, "--jitter-ns")) c.latency.jitter_ns = std::strtoull(val(), nullptr, 10);
    else if (!std::strcmp(k, "--seed")) c.latency.seed = std::strtoull(val(), nullptr, 10);
    else if (!std::strcmp(k, "--gap-ns")) gap = std::strtoull(val(), nullptr, 10);
    else if (!std::strcmp(k, "--log")) c.log_path = val();
    else if (!std::strcmp(k, "--cpus")) { if (std::sscanf(val(), "%d,%d,%d,%d,%d", c.cpu, c.cpu + 1, c.cpu + 2, c.cpu + 3, c.cpu + 4) != 5) { std::fprintf(stderr, "--cpus needs 5 numbers\n"); std::exit(2); } }
    else if (!std::strcmp(k, "--no-pin")) for (int& x : c.cpu) x = -1;
    else { std::fprintf(stderr, "unknown option %s\n", k); std::exit(2); }
  }
  if (c.latency.fixed_ns == 0) c.latency.fixed_ns = 1;
  if (gap) c.gap_tsc = u64(gap * tsc_per_ns());
  return c;
}
inline void print_result(const Result& r) {
  std::printf("events %llu  orders %llu  risk_rejects %llu  fills %llu  volume %llu\n", (unsigned long long)r.events,
    (unsigned long long)r.orders, (unsigned long long)r.risk_rejects, (unsigned long long)r.pos.fills, (unsigned long long)r.pos.volume);
  std::printf("position %lld  pnl_usd %.2f (mark-to-mid, no fees)\n", (long long)r.pos.qty, r.pnl_ticks() / 100.0);
  std::printf("order_digest %016llx  exec_digest %016llx  book_hash %016llx  log_dropped %llu  pin_failures %d\n",
    (unsigned long long)r.order_digest, (unsigned long long)r.exec_digest, (unsigned long long)r.book_hash,
    (unsigned long long)r.log_dropped, r.pin_failures);
}
}
