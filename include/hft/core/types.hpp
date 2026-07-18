#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>

namespace hft {

// ---------------------------------------------------------------------------
// Fixed-point price / quantity (8 decimal places default)
// Avoids floating-point non-determinism on the hot path.
// ---------------------------------------------------------------------------
constexpr std::int64_t kPriceScale = 100'000'000LL;  // 1e8
constexpr std::int64_t kQtyScale   = 100'000'000LL;  // 1e8

using Price   = std::int64_t;  // scaled
using Qty     = std::int64_t;  // scaled
using Notional = std::int64_t; // price * qty / scale (careful overflow)
using OrderId = std::uint64_t;
using TradeId = std::uint64_t;
using SeqNum  = std::uint64_t;
using SymbolId = std::uint16_t;
using StrategyId = std::uint16_t;

inline constexpr Price kInvalidPrice = std::numeric_limits<Price>::min();
inline constexpr Qty   kInvalidQty   = std::numeric_limits<Qty>::min();

[[nodiscard]] constexpr double price_to_double(Price p) noexcept {
  return static_cast<double>(p) / static_cast<double>(kPriceScale);
}
[[nodiscard]] constexpr double qty_to_double(Qty q) noexcept {
  return static_cast<double>(q) / static_cast<double>(kQtyScale);
}
[[nodiscard]] constexpr Price price_from_double(double d) noexcept {
  return static_cast<Price>(d * static_cast<double>(kPriceScale) + (d >= 0 ? 0.5 : -0.5));
}
[[nodiscard]] constexpr Qty qty_from_double(double d) noexcept {
  return static_cast<Qty>(d * static_cast<double>(kQtyScale) + (d >= 0 ? 0.5 : -0.5));
}

// ---------------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------------
using Clock     = std::chrono::steady_clock;
using WallClock = std::chrono::system_clock;
using TimePoint = Clock::time_point;
using WallTime  = WallClock::time_point;
using Ns        = std::chrono::nanoseconds;
using Us        = std::chrono::microseconds;
using Ms        = std::chrono::milliseconds;

[[nodiscard]] inline std::int64_t now_ns_steady() noexcept {
  return std::chrono::duration_cast<Ns>(Clock::now().time_since_epoch()).count();
}
[[nodiscard]] inline std::int64_t now_ns_wall() noexcept {
  return std::chrono::duration_cast<Ns>(WallClock::now().time_since_epoch()).count();
}

// ---------------------------------------------------------------------------
// Enums
// ---------------------------------------------------------------------------
enum class Side : std::uint8_t { Buy = 0, Sell = 1 };

[[nodiscard]] constexpr Side opposite(Side s) noexcept {
  return s == Side::Buy ? Side::Sell : Side::Buy;
}
[[nodiscard]] constexpr const char* to_string(Side s) noexcept {
  return s == Side::Buy ? "BUY" : "SELL";
}

enum class OrderType : std::uint8_t {
  Limit = 0,
  Market,
  IOC,          // Immediate-or-Cancel
  FOK,          // Fill-or-Kill
  PostOnly,     // maker-only
  StopLimit,
  StopMarket
};

enum class TimeInForce : std::uint8_t {
  GTC = 0,
  IOC,
  FOK,
  GTX  // post-only on Binance
};

enum class OrderStatus : std::uint8_t {
  New = 0,
  PendingNew,
  PartiallyFilled,
  Filled,
  PendingCancel,
  Cancelled,
  Rejected,
  Expired,
  Replaced
};

enum class ExecType : std::uint8_t {
  New = 0,
  Trade,
  Cancelled,
  Replaced,
  Rejected,
  Expired
};

enum class LiquidityFlag : std::uint8_t { Maker = 0, Taker = 1, Unknown = 2 };

enum class ExchangeId : std::uint8_t {
  BinanceFutures = 0,
  CoinbaseDeriv,
  CoinDCXDeriv,
  Simulator
};

enum class EventType : std::uint16_t {
  // Market data
  BookSnapshot = 1,
  BookDelta,
  Trade,
  BboUpdate,
  // Orders
  OrderAck,
  OrderReject,
  OrderFill,
  OrderCancelAck,
  OrderReplaceAck,
  // Control
  Timer,
  Heartbeat,
  KillSwitch,
  ConfigReload,
  StrategySignal,
  RiskAlert,
  SystemShutdown
};

// ---------------------------------------------------------------------------
// Symbol
// ---------------------------------------------------------------------------
struct SymbolInfo {
  SymbolId    id{0};
  char        name[32]{};
  Price       tick_size{1};
  Qty         lot_size{1};
  Qty         min_qty{1};
  std::uint8_t price_decimals{2};
  std::uint8_t qty_decimals{3};
  ExchangeId  exchange{ExchangeId::BinanceFutures};

  [[nodiscard]] std::string_view name_view() const noexcept {
    return std::string_view(name, strnlen(name, sizeof(name)));
  }
};

// ---------------------------------------------------------------------------
// Market data primitives (POD, cache-friendly)
// ---------------------------------------------------------------------------
struct PriceLevel {
  Price price{0};
  Qty   qty{0};
  std::uint32_t order_count{0};
};

struct TradeTick {
  SymbolId  symbol{0};
  TradeId   trade_id{0};
  Price     price{0};
  Qty       qty{0};
  Side      aggressor{Side::Buy};
  std::int64_t exchange_ts_ns{0};
  std::int64_t local_ts_ns{0};
};

struct Bbo {
  SymbolId symbol{0};
  Price    bid{0};
  Qty      bid_qty{0};
  Price    ask{0};
  Qty      ask_qty{0};
  SeqNum   seq{0};
  std::int64_t exchange_ts_ns{0};
  std::int64_t local_ts_ns{0};

  [[nodiscard]] bool valid() const noexcept { return bid > 0 && ask > 0 && ask >= bid; }
  [[nodiscard]] Price mid() const noexcept { return (bid + ask) / 2; }
  [[nodiscard]] Price spread() const noexcept { return ask - bid; }
};

// ---------------------------------------------------------------------------
// Order / fill
// ---------------------------------------------------------------------------
struct OrderRequest {
  OrderId     client_order_id{0};
  OrderId     exchange_order_id{0};
  SymbolId    symbol{0};
  StrategyId  strategy_id{0};
  Side        side{Side::Buy};
  OrderType   type{OrderType::Limit};
  TimeInForce tif{TimeInForce::GTC};
  Price       price{0};
  Qty         qty{0};
  Price       stop_price{0};
  bool        reduce_only{false};
  bool        post_only{false};
  std::int64_t created_ts_ns{0};
};

struct OrderState {
  OrderRequest req{};
  OrderStatus  status{OrderStatus::PendingNew};
  Qty          leaves_qty{0};
  Qty          filled_qty{0};
  Price        avg_fill_price{0};
  std::int64_t last_update_ts_ns{0};
  char         reject_reason[64]{};
};

struct Fill {
  OrderId     client_order_id{0};
  OrderId     exchange_order_id{0};
  TradeId     trade_id{0};
  SymbolId    symbol{0};
  StrategyId  strategy_id{0};
  Side        side{Side::Buy};
  Price       price{0};
  Qty         qty{0};
  LiquidityFlag liquidity{LiquidityFlag::Unknown};
  std::int64_t exchange_ts_ns{0};
  std::int64_t local_ts_ns{0};
  double      fee{0.0};
};

// ---------------------------------------------------------------------------
// Position
// ---------------------------------------------------------------------------
struct Position {
  SymbolId symbol{0};
  Qty      qty{0};           // signed: +long / -short
  Price    avg_entry{0};
  double   realized_pnl{0.0};
  double   unrealized_pnl{0.0};
  double   fees{0.0};

  [[nodiscard]] bool flat() const noexcept { return qty == 0; }
  [[nodiscard]] bool is_long() const noexcept { return qty > 0; }
  [[nodiscard]] bool is_short() const noexcept { return qty < 0; }
};

// ---------------------------------------------------------------------------
// Strategy signal
// ---------------------------------------------------------------------------
enum class SignalAction : std::uint8_t {
  None = 0,
  Place,
  Cancel,
  CancelReplace,
  CancelAll
};

struct StrategySignal {
  StrategyId   strategy_id{0};
  SymbolId     symbol{0};
  SignalAction action{SignalAction::None};
  OrderRequest order{};
  OrderId      target_order_id{0};  // for cancel / replace
  double       confidence{0.0};
  std::int64_t ts_ns{0};
  char         tag[32]{};
};

}  // namespace hft
