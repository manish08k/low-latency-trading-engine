#pragma once
// Matching = your order book. All delays are in simulated time.
#include "book/market_book.hpp"
namespace ts {
struct LatencyModel {
  u64 fixed_ns = 5000, jitter_ns = 1000, seed = 1;
  u64 sample() noexcept {
    u64 z = (seed += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; z ^= z >> 31;
    return fixed_ns + (jitter_ns ? z % (jitter_ns + 1) : 0);
  }
};
template <class T, u32 N> struct Ring {
  T v[N]; u32 h = 0, t = 0;
  bool empty() const { return h == t; } bool full() const { return t - h == N; }
  T& front() { return v[h % N]; } void pop() { ++h; } void push(const T& x) { v[t++ % N] = x; }
};

class SimExchange {
  struct Own { u64 id; u32 px, leaves; u8 side; };
  struct Pending { OrderRequest o; u64 due; };
  static constexpr u32 SLOTS = 64;
 public:
  explicit SimExchange(LatencyModel m = {}, size_t cap = 1u << 20) : lat_(m), book_(cap) {}
  // emit(const ExecReport&) receives reports in time order.
  template <class E> void on_order(const OrderRequest& o, E&& emit) noexcept {
    if (in_.full()) { report(o.id, o.side, ExecType::Rejected, o.px, o.qty, 0, o.sim_ts, emit); return; }
    u64 due = o.sim_ts + lat_.sample(); if (due < last_due_) due = last_due_;   // FIFO session
    last_due_ = due; in_.push({o, due});
  }
  // Apply market event e, then run our arrivals and report deliveries up to e.next_ts.
  template <class E> void on_tick(const MarketEvent& e, E&& emit) noexcept {
    if (e.kind != EvKind::End) market(e, emit);
    while (!in_.empty() && in_.front().due <= e.next_ts) { arrive(in_.front(), emit); in_.pop(); }
    flush(e.next_ts, emit);
    ExecReport w{}; w.type = ExecType::Watermark; w.ts = e.next_ts; emit(w);
  }
 private:
  Own* find(u64 id) noexcept { for (auto& x : own_) if (x.leaves && x.id == id) return &x; return nullptr; }
  template <class E> void report(u64 id, u8 side, ExecType t, u32 px, u32 qty, u32 leaves, u64 now, E& emit) noexcept {
    u64 at = now + lat_.sample(); if (at < last_rep_) at = last_rep_; last_rep_ = at;
    ExecReport r{}; r.id = id; r.side = side; r.type = t; r.px = px; r.qty = qty; r.leaves = leaves; r.ts = at;
    if (out_.full()) { emit(out_.front()); out_.pop(); }
    out_.push(r);
  }
  template <class E> void flush(u64 upto, E& emit) noexcept { while (!out_.empty() && out_.front().ts <= upto) { emit(out_.front()); out_.pop(); } }
  template <class E> struct Sink {
    SimExchange& x; E& emit; u64 now, ref; u32 from_ref = 0;
    void on_fill(u64 taker, u64 maker, u32 px, u32 qty, u32 maker_left) noexcept {
      if (maker == ref) from_ref += qty;
      if (maker & OUR_ID_BIT) if (Own* o = x.find(maker)) { o->leaves = maker_left; x.report(maker, o->side, ExecType::Fill, px, qty, maker_left, now, emit); }
      if (taker & OUR_ID_BIT) if (Own* o = x.find(taker)) { o->leaves -= qty; x.report(taker, o->side, ExecType::Fill, px, qty, o->leaves, now, emit); }
    }
  };
  template <class E> void market(const MarketEvent& e, E& emit) noexcept {
    Sink<E> s{*this, emit, e.exch_ts, e.ref};
    if (e.kind == EvKind::Execute && e.px) {
      // Replay the execution as an IOC so our quotes compete by price-time priority,
      // then remove from the historical order whatever the IOC did not take from it.
      const u64 tmp = (1ull << 62) | ++ioc_;
      book_.add_limit(tmp, e.side ^ 1, e.px, e.qty, s); book_.cancel(tmp);
      if (e.qty > s.from_ref) book_.reduce(e.ref, e.qty - s.from_ref);
    } else apply(book_, e, s);
  }
  template <class E> void arrive(const Pending& p, E& emit) noexcept {
    const OrderRequest& o = p.o;
    if (o.type == ReqType::RiskRejected) { report(o.id, o.side, ExecType::RiskRejected, o.px, o.qty, 0, p.due, emit); return; }
    if (o.type == ReqType::Cancel) {
      Own* w = find(o.id);
      if (w && book_.cancel(o.id) == lob::OK) { report(o.id, o.side, ExecType::Canceled, w->px, w->leaves, 0, p.due, emit); w->leaves = 0; }
      else report(o.id, o.side, ExecType::CancelReject, o.px, 0, 0, p.due, emit);
      return;
    }
    Own* slot = nullptr; bool cross = false;
    for (auto& x : own_) {
      if (!x.leaves) { if (!slot) slot = &x; continue; }
      if (x.side != o.side && (o.side == 0 ? o.px >= x.px : o.px <= x.px)) cross = true;
    }
    if (!slot || cross || !o.qty || o.px < lob::PX_MIN || o.px > lob::PX_MAX) { report(o.id, o.side, ExecType::Rejected, o.px, o.qty, 0, p.due, emit); return; }
    *slot = {o.id, o.px, o.qty, o.side};
    report(o.id, o.side, ExecType::Ack, o.px, o.qty, o.qty, p.due, emit);
    Sink<E> s{*this, emit, p.due, 0};
    if (book_.add_limit(o.id, o.side, o.px, o.qty, s) != lob::OK) { slot->leaves = 0; report(o.id, o.side, ExecType::Rejected, o.px, o.qty, 0, p.due, emit); }
  }
  LatencyModel lat_; Book book_; Own own_[SLOTS]{}; Ring<Pending, 1024> in_; Ring<ExecReport, 4096> out_;
  u64 last_due_ = 0, last_rep_ = 0, ioc_ = 0;
};
}
