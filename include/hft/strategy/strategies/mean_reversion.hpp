#pragma once

#include "hft/strategy/strategy.hpp"
#include "hft/market_data/indicators.hpp"

namespace hft {

class MeanReversionStrategy : public IStrategy {
public:
  MeanReversionStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "mean_reversion"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

private:
  StrategyId id_;
  SymbolId symbol_;
  double z_entry_{2.0};
  double z_exit_{0.5};
  double order_size_{0.25};
  indicators::VWAP vwap_{200};
  indicators::ZScore zscore_{200};
  int position_dir_{0};  // -1 short, 0 flat, +1 long
};

}  // namespace hft
