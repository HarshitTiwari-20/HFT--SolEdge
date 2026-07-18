#pragma once

#include "hft/strategy/strategy.hpp"

#include <vector>

namespace hft {

class VolumeProfileStrategy : public IStrategy {
public:
  VolumeProfileStrategy(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "volume_profile"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

  [[nodiscard]] double poc() const { return poc_; }
  [[nodiscard]] double hvn() const { return hvn_; }
  [[nodiscard]] double lvn() const { return lvn_; }

private:
  void rebuild_profile();

  StrategyId id_;
  SymbolId symbol_;
  int bins_{50};
  double order_size_{0.2};
  double price_min_{0};
  double price_max_{0};
  std::vector<double> hist_;
  double poc_{0};
  double hvn_{0};
  double lvn_{0};
  std::int64_t last_signal_ns_{0};
};

}  // namespace hft
