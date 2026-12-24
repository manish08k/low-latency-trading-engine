#pragma once
#include "common/messages.hpp"
#include "book_v2.hpp"       // your order book, unchanged
namespace ts {
using Book = lob::BookV2H;
struct NullSink { void on_fill(u64, u64, u32, u32, u32) noexcept {} };
// Historical event -> book (ITCH executions are reductions, not new matching).
template <class S> inline void apply(Book& b, const MarketEvent& e, S& s) noexcept {
  switch (e.kind) {
    case EvKind::Add:     b.add_limit(e.ref, e.side, e.px, e.qty, s); break;
    case EvKind::Market:  b.market(e.ref, e.side, e.qty, s); break;
    case EvKind::Cancel:  b.cancel(e.ref); break;
    case EvKind::Reduce:
    case EvKind::Execute: b.reduce(e.ref, e.qty); break;
    case EvKind::Replace: b.replace(e.ref, e.new_ref, e.px, e.qty, s); break;
    case EvKind::End:     break;
  }
}
}
