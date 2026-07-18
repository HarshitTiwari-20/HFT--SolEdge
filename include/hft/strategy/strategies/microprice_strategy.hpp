#pragma once

#include "hft/strategy/strategy.hpp"

namespace hft {

class MicropriceStrategy : public IStrategy {
public:
  MicropriceStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "microprice"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;

private:
  StrategyId id_;
  SymbolId symbol_;
  double divergence_bps_{2.0};
  double order_size_{0.2};
  std::int64_t last_signal_ns_{0};
  std::int64_t cooldown_ns_{100'000'000};
};

}  // namespace hft
