#include "common/pipeline.hpp"
#include "check.hpp"
#include "itch_builder.hpp"
#include "../bench/alloc_count.hpp"
using namespace ts;
int main() {
  Itch f;
  f.add(1000, 1, 'B', 500, 10000);
  f.add(2000, 2, 'S', 500, 10004);   // we quote 10001 / 10003
  f.add(10000, 3, 'S', 100, 10001);  // hits our bid; we cancel both quotes
  f.del(20000, 3);                   // long 100: quote 10000 / 10002
  f.add(30000, 4, 'B', 100, 10002);  // lifts our ask
  Config c; c.latency = {100, 0, 1}; c.yield = true; c.hot = &g_hot;
  const Result a = run_pipeline(f.b.data(), f.b.size(), c), b = run_pipeline(f.b.data(), f.b.size(), c);
  CHECK(a.events == 5 && a.risk_rejects == 0);
  CHECK(a.orders == 8);              // 2 new, 2 cancel, 2 new, 2 cancel
  CHECK(a.pos.fills == 2 && a.pos.volume == 200);
  CHECK(a.pos.qty == 0 && a.pos.cash == 100);       // bought 10001, sold 10002
  CHECK(a.order_digest == b.order_digest && a.exec_digest == b.exec_digest && a.pos.cash == b.pos.cash);
  CHECK(g_allocs.load() == 0);
  std::puts("pipeline PASS");
}
