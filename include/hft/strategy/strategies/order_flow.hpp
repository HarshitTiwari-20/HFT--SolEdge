#pragma once

#include "hft/strategy/strategy.hpp"
#include "hft/market_data/indicators.hpp"

namespace hft {

class OrderFlowStrategy : public IStrategy {
public:
  OrderFlowStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "order_flow"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

private:
  StrategyId id_;
  SymbolId symbol_;
  double delta_threshold_{20.0};
  double order_size_{0.2};
  indicators::OrderFlowDelta flow_;
  std::int64_t window_ns_{1'000'000'000};
  std::int64_t window_start_{0};
  std::int64_t last_signal_ns_{0};
};

}  // namespace hft
