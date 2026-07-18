#pragma once

#include "hft/strategy/strategy.hpp"
#include "hft/market_data/indicators.hpp"

namespace hft {

class TrendFollowingStrategy : public IStrategy {
public:
  TrendFollowingStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "trend_following"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

private:
  StrategyId id_;
  SymbolId symbol_;
  double order_size_{0.25};
  indicators::EMA ema_fast_{20};
  indicators::EMA ema_slow_{50};
  indicators::ADX adx_{14};
  double adx_min_{20.0};
  int position_dir_{0};
  double last_high_{0}, last_low_{0}, last_close_{0};
};

}  // namespace hft
