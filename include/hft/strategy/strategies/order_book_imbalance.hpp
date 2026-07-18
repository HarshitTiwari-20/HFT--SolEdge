#pragma once

#include "hft/strategy/strategy.hpp"

namespace hft {

class OrderBookImbalanceStrategy : public IStrategy {
public:
  OrderBookImbalanceStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "order_book_imbalance"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;

private:
  StrategyId id_;
  SymbolId symbol_;
  double threshold_{0.3};
  double order_size_{0.2};
  std::size_t levels_{5};
  double cooldown_ms_{100};
  std::int64_t last_signal_ns_{0};
};

}  // namespace hft
