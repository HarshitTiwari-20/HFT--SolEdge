#pragma once

#include "hft/strategy/strategy.hpp"

#include <deque>

namespace hft {

class MomentumIgnitionStrategy : public IStrategy {
public:
  MomentumIgnitionStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "momentum_ignition"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

private:
  struct AggTrade {
    std::int64_t ts_ns;
    Side side;
    double qty;
  };

  StrategyId id_;
  SymbolId symbol_;
  double burst_volume_{50.0};
  std::int64_t window_ns_{500'000'000};
  double order_size_{0.3};
  int min_consecutive_{3};
  std::deque<AggTrade> window_;
};

}  // namespace hft
