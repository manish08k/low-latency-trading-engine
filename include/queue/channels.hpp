#pragma once
#include "common/platform.hpp"
#include "spsc/spsc_queue.hpp"
namespace ts {
template <class T> using Queue = spsc::SpscQueue<T, 1u << 14>;
// yield=true is only for machines with fewer cores than threads.
struct Spin { bool yield = false; void wait() const noexcept { if (yield) sched_yield(); else _mm_pause(); } };
template <class Q, class T> inline void push(Q& q, const T& v, Spin s) noexcept { while (!q.try_push(v)) s.wait(); }
template <class Q, class T> inline void pop(Q& q, T& v, Spin s) noexcept { while (!q.try_pop(v)) s.wait(); }
}
