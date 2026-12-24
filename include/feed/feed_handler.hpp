#pragma once
// Uses your zero-copy fh::itch parser; adds locate filtering, the non-standard 'M', and ref -> side/price.
#include "common/platform.hpp"
#include "itch50.hpp"
#include "hashmap.hpp"
#include <vector>
namespace ts {
class RefTable {                     // needed because E/X/D carry no side or price
 public:
  struct Ord { u32 px, qty; u8 side; };
  explicit RefTable(u32 cap) : map_(cap), pool_(cap), free_(cap) { for (u32 i = 0; i < cap; ++i) free_[i] = cap - 1 - i; top_ = cap; }
  void add(u64 ref, u8 side, u32 px, u32 qty) noexcept {
    if (!ref || !top_) return;
    u32 i = free_[top_ - 1];
    if (map_.insert(ref, i)) { --top_; pool_[i] = {px, qty, side}; }
  }
  Ord reduce(u64 ref, u32 qty) noexcept {   // returns the order as it was before
    size_t s = map_.find(ref); if (s == size_t(-1)) return {0, 0, 0};
    u32 i = map_.val(s); Ord was = pool_[i];
    if (qty >= was.qty) { map_.erase_slot(s); free_[top_++] = i; } else pool_[i].qty -= qty;
    return was;
  }
 private:
  lob::FlatIdMap<true> map_; std::vector<Ord> pool_; std::vector<u32> free_; u32 top_;
};

class FeedHandler {
 public:
  FeedHandler(const u8* p, size_t n, u16 locate, u32 cap = 1u << 20) : p_(p), end_(p + n), loc_(locate), refs_(cap) {
    for (const u8* q = p; q + 2 <= end_;) {       // startup pass: timestamps, for MarketEvent::next_ts
      u32 len = fh::ld16(q); if (q + 2 + len > end_) break;
      if (wanted(q + 2, len)) times_.push_back(fh::ld48(q + 7));
      q += 2 + len;
    }
  }
  size_t count() const { return times_.size(); }
  bool next(MarketEvent& e) noexcept {
    while (p_ + 2 <= end_) {
      u32 len = fh::ld16(p_); if (p_ + 2 + len > end_) break;
      const u8* m = p_ + 2; p_ += 2 + len;
      if (!wanted(m, len)) continue;
      e = {}; e.tsc_read = rdtsc(); e.seq = u32(i_);
      e.exch_ts = times_[i_]; e.next_ts = i_ + 1 < times_.size() ? times_[i_ + 1] : ~0ull; ++i_;
      out_ = &e;
      if (m[0] == 'M') { (*this)(*reinterpret_cast<const fh::itch::AddOrder*>(m)); e.kind = EvKind::Market; }
      else fh::itch::dispatch<FeedHandler, false>(m, len, *this, st_);
      e.tsc_parsed = rdtsc();
      return true;
    }
    return false;
  }
  template <class T> void operator()(const T&) noexcept {}
  void operator()(const fh::itch::AddOrder& m) noexcept {
    auto& e = *out_; e.kind = EvKind::Add; e.ref = m.ref.get(); e.side = m.side == 'B' ? 0 : 1;
    e.qty = m.shares.get(); e.px = m.price.get() / 100;
    if (m.h.type != 'M') refs_.add(e.ref, e.side, e.px, e.qty);
  }
  void operator()(const fh::itch::AddOrderMpid& m) noexcept { (*this)(m.a); }
  void operator()(const fh::itch::OrderExecuted& m) noexcept { down(EvKind::Execute, m.ref.get(), m.shares.get()); }
  void operator()(const fh::itch::OrderExecutedPrice& m) noexcept { (*this)(m.e); }
  void operator()(const fh::itch::OrderCancel& m) noexcept { down(EvKind::Reduce, m.ref.get(), m.shares.get()); }
  void operator()(const fh::itch::OrderDelete& m) noexcept { down(EvKind::Cancel, m.ref.get(), ~0u); }
  void operator()(const fh::itch::OrderReplace& m) noexcept {
    auto was = refs_.reduce(m.orig.get(), ~0u);
    auto& e = *out_; e.kind = EvKind::Replace; e.ref = m.orig.get(); e.new_ref = m.neu.get();
    e.side = was.side; e.qty = m.shares.get(); e.px = m.price.get() / 100;
    if (was.qty) refs_.add(e.new_ref, e.side, e.px, e.qty);
  }
 private:
  bool wanted(const u8* m, u32 len) const noexcept {
    if (len < 19 || fh::ld16(m + 1) != loc_) return false;
    if (m[0] == 'M') return len == 36;
    switch (m[0]) { case 'A': case 'F': case 'E': case 'C': case 'X': case 'D': case 'U': return fh::itch::LEN.v[m[0]] == len; default: return false; }
  }
  void down(EvKind k, u64 ref, u32 qty) noexcept {
    auto was = refs_.reduce(ref, qty);
    auto& e = *out_; e.kind = k; e.ref = ref; e.qty = qty; e.side = was.side; e.px = was.px;
  }
  const u8* p_; const u8* end_; u16 loc_; size_t i_ = 0; MarketEvent* out_ = nullptr;
  RefTable refs_; std::vector<u64> times_; fh::itch::ParseStats st_;
};
}
