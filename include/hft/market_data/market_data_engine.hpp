#pragma once

#include "hft/core/event.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/core/types.hpp"
#include "hft/market_data/indicators.hpp"
#include "hft/market_data/order_book.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace hft {

/// Per-symbol derived market features updated on every book/trade event.
struct MarketFeatures {
  SymbolId symbol{0};
  Bbo bbo{};
  Price mid{0};
  Price micro{0};
  Price weighted_mid{0};
  Price spread{0};
  double spread_bps{0};
  double imbalance{0};
  double vwap{0};
  double realized_vol{0};
  double ofi_delta{0};   // order flow delta
  double cvd{0};
  std::int64_t last_update_ns{0};
};

/// Maintains books + features; publishes normalized events to EventEngine.
class MarketDataEngine : public IEventHandler {
public:
  explicit MarketDataEngine(EventEngine* bus = nullptr);

  void set_event_engine(EventEngine* bus) { bus_ = bus; }

  void add_symbol(SymbolId id);
  [[nodiscard]] OrderBook* book(SymbolId id);
  [[nodiscard]] const OrderBook* book(SymbolId id) const;
  [[nodiscard]] const MarketFeatures* features(SymbolId id) const;

  /// Direct feed API (from exchange adapter or backtest).
  void on_snapshot(const BookSnapshotEvent& snap);
  void on_delta(const BookDeltaEvent& delta);
  void on_trade(const TradeTick& trade);
  void on_bbo(const Bbo& bbo);

  /// IEventHandler — process book/trade events from bus (optional loopback).
  void on_event(const Event& event) override;

  /// Re-request snapshot callback
  using SnapshotRequestFn = std::function<void(SymbolId)>;
  void set_snapshot_request(SnapshotRequestFn fn) { snapshot_req_ = std::move(fn); }

  [[nodiscard]] std::uint64_t gap_count() const noexcept { return gaps_; }
  [[nodiscard]] std::uint64_t update_count() const noexcept { return updates_; }

private:
  void recompute_features(SymbolId id, std::int64_t ts_ns);
  void publish_bbo(SymbolId id);

  EventEngine* bus_{nullptr};
  std::unordered_map<SymbolId, std::unique_ptr<OrderBook>> books_;
  std::unordered_map<SymbolId, MarketFeatures> features_;
  std::unordered_map<SymbolId, indicators::VWAP> vwaps_;
  std::unordered_map<SymbolId, indicators::RealizedVolatility> vols_;
  std::unordered_map<SymbolId, indicators::OrderFlowDelta> flows_;
  SnapshotRequestFn snapshot_req_;
  std::uint64_t gaps_{0};
  std::uint64_t updates_{0};
};

}  // namespace hft
