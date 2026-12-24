#include "common/pipeline.hpp"
#include "check.hpp"
#include "itch_builder.hpp"
using namespace ts;
static void test_queue() {
  auto q = std::make_unique<Queue<ExecReport>>(); ExecReport x{};
  CHECK(!q->try_pop(x));
  for (u64 i = 0; i < q->capacity(); ++i) { x.id = i; CHECK(q->try_push(x)); }
  CHECK(!q->try_push(x)); CHECK(q->try_pop(x) && x.id == 0);
}
static void test_feed() {
  Itch f; f.add(10, 7, 'S', 300, 500); f.frame('A', 36, 11, 2); f.exec(20, 7, 100); f.del(30, 7);
  FeedHandler h(f.b.data(), f.b.size(), 1); MarketEvent e;
  CHECK(h.count() == 3);
  CHECK(h.next(e) && e.kind == EvKind::Add && e.px == 500 && e.side == 1 && e.next_ts == 20);
  CHECK(h.next(e) && e.kind == EvKind::Execute && e.px == 500 && e.side == 1 && e.qty == 100);
  CHECK(h.next(e) && e.kind == EvKind::Cancel && e.next_ts == ~0ull);
  CHECK(!h.next(e));
}
static void test_position() {
  Position p; ExecReport r{}; r.type = ExecType::Fill; r.side = 0; r.qty = 100; r.px = 10; p.on_exec_report(r);
  r.side = 1; r.px = 12; p.on_exec_report(r);
  CHECK(p.qty == 0 && p.cash == 200 && p.pnl2(22) == 400 && p.fills == 2);
}
static void test_risk() {
  RiskLimits l; l.max_orders_per_window = 2; l.window_ns = 100;
  auto order = [] { OrderRequest o{}; o.qty = 100; o.px = 1000; o.mid = 1000; return o; };
  RiskChecker r(l);
  auto o = order(); o.qty = 501; CHECK(r.check(o) == Risk::Size);
  o = order(); o.position = 950; CHECK(r.check(o) == Risk::Position);
  o = order(); o.side = 1; o.position = -950; CHECK(r.check(o) == Risk::Position);
  o = order(); o.px = o.mid = 200000; o.position = 500; CHECK(r.check(o) == Risk::Notional);
  o = order(); o.px = 1051; CHECK(r.check(o) == Risk::Band);
  o = order(); CHECK(r.check(o) == Risk::Ok); CHECK(r.check(o) == Risk::Ok); CHECK(r.check(o) == Risk::Rate);
  o.sim_ts = 100; CHECK(r.check(o) == Risk::Ok);
}
static void test_strategy() {
  MarketMaker s; MarketEvent e{}; std::vector<OrderRequest> out; auto f = [&](OrderRequest& o) { out.push_back(o); };
  s.on_market_event(e, {100, 104}, f);
  CHECK(out.size() == 2 && out[0].px == 101 && out[1].px == 103);
  ExecReport r{}; r.id = out[0].id; r.side = 0; r.type = ExecType::Fill; r.qty = 100; r.px = 101; r.leaves = 0;
  s.on_exec_report(r); out.clear();
  s.on_market_event(e, {100, 104}, f);                 // long one lot: skew down
  CHECK(s.pos.qty == 100 && out.size() == 2 && out[0].type == ReqType::New && out[0].px == 100 && out[1].type == ReqType::Cancel);
}
// Returns reports for: our order arriving, then one historical event.
static std::vector<ExecReport> exchange_case(u8 our_side, u32 our_px, MarketEvent e) {
  auto x = std::make_unique<SimExchange>(LatencyModel{10, 0, 1});
  std::vector<ExecReport> v; auto emit = [&](const ExecReport& r) { if (r.type != ExecType::Watermark) v.push_back(r); };
  OrderRequest o{}; o.id = OUR_ID_BIT | 1; o.side = our_side; o.px = our_px; o.qty = 100; x->on_order(o, emit);
  MarketEvent first{}; first.kind = EvKind::Add; first.ref = 5; first.side = 1; first.px = 105; first.qty = 100; first.exch_ts = 1; first.next_ts = 50;
  x->on_tick(first, emit); e.exch_ts = 50; e.next_ts = ~0ull; x->on_tick(e, emit);
  return v;
}
static void test_exchange() {
  MarketEvent sell{}; sell.kind = EvKind::Add; sell.ref = 6; sell.side = 1; sell.px = 100; sell.qty = 40;
  auto v = exchange_case(0, 100, sell);
  CHECK(v.size() == 2 && v[0].type == ExecType::Ack && v[0].ts == 20 && v[1].type == ExecType::Fill && v[1].qty == 40 && v[1].leaves == 60);
  MarketEvent ex{}; ex.kind = EvKind::Execute; ex.ref = 5; ex.side = 1; ex.px = 105; ex.qty = 100;
  v = exchange_case(1, 104, ex);                        // our better-priced ask is hit first
  CHECK(v.size() == 2 && v[1].type == ExecType::Fill && v[1].px == 104 && v[1].qty == 100);
  v = exchange_case(1, 105, ex);                        // same price, we arrived after ref 5
  CHECK(v.size() == 1);
}
static void test_logger() {
  const char* path = "test_log.csv";
  { AsyncLogger l(path, -1, Spin{true}); l.log(0, {1, 2, 3, 4, 5, 6}); l.stop(); CHECK(l.dropped() == 0); }
  std::FILE* f = std::fopen(path, "r"); CHECK(f); char line[128]; CHECK(std::fgets(line, sizeof line, f)); std::fclose(f);
  CHECK(std::string(line) == "0,5,6,1,2,3,4\n"); std::remove(path);
}
#include <string>
int main() { test_queue(); test_feed(); test_position(); test_risk(); test_strategy(); test_exchange(); test_logger(); std::puts("units PASS"); }
