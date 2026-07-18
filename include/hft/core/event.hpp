#pragma once

#include "hft/core/types.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <variant>

namespace hft {

// ---------------------------------------------------------------------------
// Event payloads (POD / small, suitable for lock-free queues)
// ---------------------------------------------------------------------------
struct BookDeltaLevel {
  Price price{0};
  Qty   qty{0};   // 0 = delete
  Side  side{Side::Buy};
};

struct BookDeltaEvent {
  SymbolId symbol{0};
  SeqNum   first_seq{0};
  SeqNum   last_seq{0};
  SeqNum   prev_seq{0};
  std::uint16_t bid_count{0};
  std::uint16_t ask_count{0};
  std::int64_t exchange_ts_ns{0};
  std::int64_t local_ts_ns{0};
  // Inline small number of levels; overflow uses external buffer id
  static constexpr std::size_t kInlineLevels = 16;
  std::array<BookDeltaLevel, kInlineLevels> levels{};
};

struct BookSnapshotEvent {
  SymbolId symbol{0};
  SeqNum   seq{0};
  std::uint16_t bid_count{0};
  std::uint16_t ask_count{0};
  std::int64_t exchange_ts_ns{0};
  std::int64_t local_ts_ns{0};
  static constexpr std::size_t kInlineLevels = 32;
  std::array<PriceLevel, kInlineLevels> bids{};
  std::array<PriceLevel, kInlineLevels> asks{};
};

struct TradeEvent {
  TradeTick tick{};
};

struct BboEvent {
  Bbo bbo{};
};

struct OrderAckEvent {
  OrderId client_order_id{0};
  OrderId exchange_order_id{0};
  OrderStatus status{OrderStatus::New};
  std::int64_t ts_ns{0};
};

struct OrderRejectEvent {
  OrderId client_order_id{0};
  char reason[64]{};
  std::int64_t ts_ns{0};
};

struct OrderFillEvent {
  Fill fill{};
};

struct OrderCancelAckEvent {
  OrderId client_order_id{0};
  OrderId exchange_order_id{0};
  std::int64_t ts_ns{0};
};

struct TimerEvent {
  std::uint32_t timer_id{0};
  std::int64_t scheduled_ns{0};
  std::int64_t fire_ns{0};
};

struct HeartbeatEvent {
  ExchangeId exchange{ExchangeId::Simulator};
  std::int64_t exchange_ts_ns{0};
  std::int64_t local_ts_ns{0};
  std::int64_t rtt_ns{0};
};

struct KillSwitchEvent {
  char reason[128]{};
  std::int64_t ts_ns{0};
};

struct StrategySignalEvent {
  StrategySignal signal{};
};

struct RiskAlertEvent {
  enum class Level : std::uint8_t { Info, Warning, Critical } level{Level::Warning};
  char message[128]{};
  std::int64_t ts_ns{0};
};

struct SystemShutdownEvent {
  char reason[64]{};
  std::int64_t ts_ns{0};
};

// Unified event envelope for the event bus.
struct Event {
  EventType type{EventType::Timer};
  std::int64_t enqueue_ts_ns{0};

  // Use a discriminated union for fixed size (no heap).
  union Payload {
    BookDeltaEvent     book_delta;
    BookSnapshotEvent  book_snapshot;
    TradeEvent         trade;
    BboEvent           bbo;
    OrderAckEvent      order_ack;
    OrderRejectEvent   order_reject;
    OrderFillEvent     order_fill;
    OrderCancelAckEvent order_cancel;
    TimerEvent         timer;
    HeartbeatEvent     heartbeat;
    KillSwitchEvent    kill;
    StrategySignalEvent strategy_signal;
    RiskAlertEvent     risk_alert;
    SystemShutdownEvent shutdown;

    Payload() : book_delta{} {}
  } payload{};

  static Event make(EventType t) {
    Event e;
    e.type = t;
    e.enqueue_ts_ns = now_ns_steady();
    return e;
  }
};

// Size check — keep events reasonably small for queue throughput.
static_assert(sizeof(Event) <= 4096, "Event too large for hot queue");

/// Subscriber callback interface.
class IEventHandler {
public:
  virtual ~IEventHandler() = default;
  virtual void on_event(const Event& event) = 0;
};

}  // namespace hft
