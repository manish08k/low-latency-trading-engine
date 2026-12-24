#pragma once
#include "common/messages.hpp"
#include <array>
namespace ts {
struct RiskLimits {
  u32 max_order_qty = 500; i64 max_position = 1000; i64 max_notional = 100'000'000;  // tick*shares
  u32 price_band = 50; u32 max_orders_per_window = 1000; u64 window_ns = 1'000'000'000;
};
enum class Risk : u8 { Ok, Size, Position, Notional, Band, Rate };
class RiskChecker {
 public:
  explicit RiskChecker(RiskLimits l = {}) : l_(l) { if (l_.max_orders_per_window > ring_.size()) l_.max_orders_per_window = u32(ring_.size()); }
  Risk check(const OrderRequest& o) noexcept {
    if (!o.qty || o.qty > l_.max_order_qty) return Risk::Size;
    const i64 worst = o.side == 0 ? o.position + o.open_buy + o.qty : o.position - i64(o.open_sell) - o.qty;
    const i64 a = worst < 0 ? -worst : worst;
    if (o.side == 0 ? worst > l_.max_position : worst < -l_.max_position) return Risk::Position;
    if (a * i64(o.px) > l_.max_notional) return Risk::Notional;
    const u32 d = o.px > o.mid ? o.px - o.mid : o.mid - o.px;
    if (d > l_.price_band) return Risk::Band;
    if (!l_.max_orders_per_window) return Risk::Rate;
    u64& oldest = ring_[n_ % l_.max_orders_per_window];       // sim time, so replay is deterministic
    if (n_ >= l_.max_orders_per_window && o.sim_ts - oldest < l_.window_ns) return Risk::Rate;
    oldest = o.sim_ts; ++n_;
    return Risk::Ok;
  }
 private:
  RiskLimits l_; std::array<u64, 4096> ring_{}; u64 n_ = 0;
};
}
