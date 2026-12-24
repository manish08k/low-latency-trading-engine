#pragma once
#include "common/messages.hpp"
namespace ts {
struct Position {
  i64 qty = 0, cash = 0; u64 fills = 0, volume = 0;          // cash in tick*shares
  void on_exec_report(const ExecReport& r) noexcept {
    if (r.type != ExecType::Fill) return;
    i64 s = r.side == 0 ? i64(r.qty) : -i64(r.qty);
    qty += s; cash -= s * i64(r.px); ++fills; volume += r.qty;
  }
  i64 pnl2(u32 mid2) const noexcept { return 2 * cash + qty * i64(mid2); }   // twice the mark-to-mid PnL
};
}
