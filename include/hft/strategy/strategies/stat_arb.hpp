#pragma once

#include "hft/strategy/strategy.hpp"
#include "hft/market_data/indicators.hpp"

#include <vector>

namespace hft {

/// Reusable cointegration / spread framework (single-name placeholder for SOL/USDC).
/// When only one symbol is available, models mean-reversion of price vs rolling VWAP
/// as a degenerate pairs spread; multi-symbol extension points are provided.
class StatArbFramework : public IStrategy {
public:
  StatArbFramework(StrategyId id, SymbolId symbol);

  std::string_view name() const override { return "stat_arb"; }
  StrategyId id() const override { return id_; }
  SymbolId symbol() const override { return symbol_; }

  void configure(const std::map<std::string, double>& params) override;
  void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) override;
  void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                std::vector<StrategySignal>& out) override;

  /// Hedge ratio (OLS beta) for y ~ alpha + beta * x
  static double hedge_ratio(const std::vector<double>& y, const std::vector<double>& x);

  /// Engle-Granger style residual series z-score
  [[nodiscard]] double spread_z() const { return last_z_; }
  [[nodiscard]] double hedge_beta() const { return beta_; }

private:
  StrategyId id_;
  SymbolId symbol_;
  double z_entry_{2.0};
  double z_exit_{0.5};
  double order_size_{0.2};
  std::size_t lookback_{500};
  double beta_{1.0};
  indicators::VWAP vwap_{500};
  indicators::ZScore spread_z_{200};
  double last_z_{0};
  int position_dir_{0};
  std::vector<double> y_hist_;
  std::vector<double> x_hist_;
};

}  // namespace hft
