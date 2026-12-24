#pragma once
#include <cstdint>
#include <type_traits>
namespace ts {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using i64 = int64_t;
// Prices are integer ticks ($0.01). Times named *_ts are simulated (ITCH) ns; tsc_* are CPU ticks.
inline constexpr u64 OUR_ID_BIT = 1ull << 63;   // keeps our ids apart from ITCH refs
enum class EvKind : u8 { Add, Cancel, Reduce, Execute, Replace, Market, End };
struct alignas(64) MarketEvent {
  EvKind kind; u8 side; u16 pad; u32 px, qty, seq;
  u64 ref, new_ref, exch_ts, next_ts, tsc_read, tsc_parsed;   // tsc_read = ingress stamp
};
enum class ReqType : u8 { New, Cancel, RiskRejected };
struct alignas(64) OrderRequest {
  u64 id, sim_ts, tsc_read, tsc_parsed, tsc_book, tsc_decision;
  i64 position; u32 px, qty, mid, open_buy, open_sell; ReqType type; u8 side;
};
enum class ExecType : u8 { Ack, Fill, Canceled, CancelReject, Rejected, RiskRejected, Watermark };
struct alignas(64) ExecReport { u64 id, ts; u32 px, qty, leaves; ExecType type; u8 side; };
enum class Tag : u8 { Order, Tick };
struct alignas(64) PipeMsg { union { OrderRequest order; MarketEvent tick; }; Tag tag; };
static_assert(std::is_trivially_copyable_v<MarketEvent> && sizeof(MarketEvent) == 64);
static_assert(std::is_trivially_copyable_v<OrderRequest>);
static_assert(std::is_trivially_copyable_v<ExecReport> && sizeof(ExecReport) == 64);
static_assert(std::is_trivially_copyable_v<PipeMsg>);
inline u64 mix(u64 h, u64 v) noexcept { return (h ^ v) * 0x100000001B3ull; }
}
