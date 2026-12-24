#pragma once
#include "position.hpp"
namespace ts {
struct Top { u32 bid, ask; };
template <class D> struct StrategyBase {       // CRTP, no virtual calls
  template <class Out> void on_market_event(const MarketEvent& e, Top t, Out&& out) noexcept { static_cast<D*>(this)->market(e, t, out); }
  void on_exec_report(const ExecReport& r) noexcept { pos.on_exec_report(r); static_cast<D*>(this)->report(r); }
  Position pos;
};
struct MmParams { int half_spread = 1; int skew_per_lot = 1; u32 lot = 100; i64 max_position = 1000; };

class MarketMaker : public StrategyBase<MarketMaker> {
  enum class St : u8 { Idle, Live, Cancelling };
  struct Quote { u64 id = 0; u32 px = 0, leaves = 0, rejected_px = 0; St st = St::Idle; };
 public:
  explicit MarketMaker(MmParams p = {}) : p_(p) {}
  template <class Out> void market(const MarketEvent& e, Top t, Out& out) noexcept {
    if (!t.bid || !t.ask) return;
    const i64 sum = i64(t.bid) + t.ask, skew = pos.qty / i64(p_.lot) * p_.skew_per_lot;
    i64 px[2] = { sum / 2 - p_.half_spread - skew, (sum + 1) / 2 + p_.half_spread - skew };
    if (px[0] >= i64(t.ask)) px[0] = i64(t.ask) - 1;           // stay passive
    if (px[1] <= i64(t.bid)) px[1] = i64(t.bid) + 1;
    for (u8 s = 0; s < 2; ++s) {
      Quote& q = q_[s];
      const bool want = px[s] > 0 && (s == 0 ? pos.qty + i64(p_.lot) <= p_.max_position : pos.qty - i64(p_.lot) >= -p_.max_position);
      OrderRequest o{}; o.side = s; o.sim_ts = e.exch_ts; o.mid = u32(sum / 2); o.position = pos.qty;
      if (q.st == St::Live && (!want || q.px != u32(px[s]))) {
        o.type = ReqType::Cancel; o.id = q.id; o.px = q.px; o.qty = q.leaves; q.st = St::Cancelling; out(o);
      } else if (q.st == St::Idle && want && u32(px[s]) != q.rejected_px) {
        const Quote& other = q_[s ^ 1];                        // never cross our own quote
        if (other.st != St::Idle && (s == 0 ? px[s] >= other.px : px[s] <= other.px)) continue;
        q = {OUR_ID_BIT | ++next_, u32(px[s]), p_.lot, 0, St::Live};
        o.type = ReqType::New; o.id = q.id; o.px = q.px; o.qty = q.leaves; out(o);
      }
    }
  }
  void report(const ExecReport& r) noexcept {
    Quote& q = q_[r.side];
    if (r.id != q.id) return;
    switch (r.type) {
      case ExecType::Fill: q.leaves = r.leaves; if (!r.leaves) q.st = St::Idle; break;
      case ExecType::Canceled: case ExecType::CancelReject: q.st = St::Idle; break;
      case ExecType::Rejected: case ExecType::RiskRejected: q.st = St::Idle; q.rejected_px = q.px; break;   // don't resend the same price
      default: break;
    }
  }
 private:
  MmParams p_; Quote q_[2]; u64 next_ = 0;
};
}
