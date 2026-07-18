#pragma once

#include "hft/strategy/strategy.hpp"
#include "hft/market_data/indicators.hpp"

namespace hft {

/// Inventory-aware market making with dynamic spread and volatility adjustment.
class MarketMakingStrategy : public IStrategy {
public:
  MarketMakingStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "market_making"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_fill(const Fill& fill) override;
  void on_timer(std::int64_t now_ns, std::vector<StrategySignal>& out) override;

private:
  void cancel_quotes(std::vector<StrategySignal>& out);
  Price round_tick(Price p) const;

  StrategyId id_;
  SymbolId symbol_;
  double base_spread_bps_{5.0};
  double inventory_skew_{0.5};
  double order_size_{0.5};
  double max_inventory_{10.0};
  double vol_mult_{1.0};
  Price tick_{price_from_double(0.01)};

  OrderId bid_oid_{0};
  OrderId ask_oid_{0};
  Price last_bid_{0};
  Price last_ask_{0};
  Qty inventory_{0};
  indicators::RealizedVolatility vol_{100};
  std::int64_t last_quote_ns_{0};
  std::int64_t min_quote_interval_ns_{50'000'000};  // 50ms
};

}  // namespace hft
