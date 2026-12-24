#include "common/cli.hpp"
#include "alloc_count.hpp"
#include <algorithm>
using namespace ts;
int main(int argc, char** argv) {
  if (argc < 2) { std::fprintf(stderr, "usage: pipeline_bench <feed.itch> [options]\n"); return 2; }
  auto d = read_file(argv[1]); Config c = parse_args(argc, argv, 10000); c.hot = &g_hot;
  const double tpn = tsc_per_ns(); const Result r = run_pipeline(d.data(), d.size(), c);
  print_result(r);
  std::printf("operator_new_in_hot_loop %lu  samples %zu\n", g_allocs.load(), r.traces.size());
  if (r.traces.size() < 100) return 1;
  const size_t skip = r.traces.size() / 10;          // warm-up
  auto row = [&](const char* name, u64 Trace::*from, u64 Trace::*to) {
    std::vector<u64> v; for (size_t i = skip; i < r.traces.size(); ++i) v.push_back(r.traces[i].*to - r.traces[i].*from);
    std::sort(v.begin(), v.end());
    auto q = [&](double p) { return v[size_t(p * (v.size() - 1))] / tpn; };
    std::printf("| %-16s | %10.0f | %10.0f | %10.0f |\n", name, q(.50), q(.99), q(.999));
  };
  std::puts("| stage (ns)       |        p50 |        p99 |      p99.9 |\n|---|---:|---:|---:|");
  row("read->parsed", &Trace::read, &Trace::parsed);
  row("parsed->book", &Trace::parsed, &Trace::book);
  row("book->decision", &Trace::book, &Trace::decision);
  row("decision->risk", &Trace::decision, &Trace::risk);
  row("tick-to-trade", &Trace::read, &Trace::risk);
}
