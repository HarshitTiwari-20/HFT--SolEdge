#pragma once

#include "hft/strategy/strategy.hpp"

namespace hft {

/// Detects iceberg / fake walls / absorption patterns from book + trades.
class LiquidityDetectionStrategy : public IStrategy {
public:
  LiquidityDetectionStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "liquidity_detection"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

private:
  StrategyId id_;
  SymbolId symbol_;
  double wall_multiplier_{5.0};
  double order_size_{0.2};
  Price wall_bid_{0};
  Price wall_ask_{0};
  Qty wall_bid_qty_{0};
  Qty wall_ask_qty_{0};
  double absorbed_at_bid_{0};
  double absorbed_at_ask_{0};
};

}  // namespace hft
