#pragma once
// Include in exactly one translation unit: counts operator new while `hot` is set.
#include <atomic>
#include <cstdlib>
#include <new>
inline std::atomic<bool> g_hot{false}; inline std::atomic<unsigned long> g_allocs{0};
inline void* counted(std::size_t n, std::size_t al) {
  if (g_hot.load(std::memory_order_relaxed)) ++g_allocs;
  void* p = al > alignof(std::max_align_t) ? std::aligned_alloc(al, (n + al - 1) / al * al) : std::malloc(n ? n : 1);
  if (!p) std::abort();
  return p;
}
void* operator new(std::size_t n) { return counted(n, 1); }
void* operator new[](std::size_t n) { return counted(n, 1); }
void* operator new(std::size_t n, std::align_val_t a) { return counted(n, std::size_t(a)); }
void* operator new[](std::size_t n, std::align_val_t a) { return counted(n, std::size_t(a)); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }
void operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::align_val_t) noexcept { std::free(p); }
void operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
