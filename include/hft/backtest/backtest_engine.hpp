#pragma once

#include "hft/core/config.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/exchange/exchange_adapter.hpp"
#include "hft/execution/execution_engine.hpp"
#include "hft/execution/order_manager.hpp"
#include "hft/execution/position_manager.hpp"
#include "hft/market_data/market_data_engine.hpp"
#include "hft/metrics/performance.hpp"
#include "hft/risk/risk_engine.hpp"
#include "hft/strategy/strategy_engine.hpp"

#include <string>
#include <vector>

namespace hft {

struct BacktestTradeRecord {
  std::int64_t ts_ns{0};
  SymbolId symbol{0};
  Side side{Side::Buy};
  Price price{0};
  Qty qty{0};
  double pnl{0};
  double fee{0};
};

struct BacktestReport {
  double total_pnl{0};
  double total_fees{0};
  double sharpe{0};
  double sortino{0};
  double profit_factor{0};
  double win_rate{0};
  double max_drawdown{0};
  double avg_trade{0};
  double expectancy{0};
  double inventory_risk{0};
  std::uint64_t num_trades{0};
  std::uint64_t num_events{0};
  double avg_latency_us{0};
  double p99_latency_us{0};
  std::vector<double> equity_curve;
};

/// Tick / order-book replay with latency, slippage, queue, fees.
class BacktestEngine {
public:
  explicit BacktestEngine(AppConfig cfg);

  void set_strategies(StrategyEngine& se) { strategies_ = &se; }

  /// Generate synthetic SOL-like path if no file data (for demos/tests).
  void generate_synthetic(std::size_t n_ticks, double start_price = 150.0,
                          std::uint32_t seed = 42);

  /// Load simple CSV: ts_ns,type,price,qty,side  type=T|B|A (trade/bid/ask top)
  bool load_csv(const std::string& path);

  BacktestReport run();

  [[nodiscard]] const PositionManager& positions() const { return pm_; }
  [[nodiscard]] const std::vector<BacktestTradeRecord>& trades() const { return trade_log_; }

private:
  void on_fill_local(const Fill& f);
  void step_book_from_mid(SymbolId sym, Price mid, Qty bid_sz, Qty ask_sz, SeqNum seq,
                          std::int64_t ts);

  AppConfig cfg_;
  EventEngine bus_;
  MarketDataEngine md_;
  OrderManager om_;
  PositionManager pm_;
  RiskEngine risk_;
  ExecutionEngine exec_;
  SimulatorExchange sim_;
  StrategyEngine* strategies_{nullptr};
  PerformanceTracker metrics_;

  struct Tick {
    std::int64_t ts_ns{0};
    enum class Type { Trade, Book } type{Type::Book};
    Price price{0};
    Qty qty{0};
    Side side{Side::Buy};
    Price bid{0};
    Price ask{0};
    Qty bid_qty{0};
    Qty ask_qty{0};
  };
  std::vector<Tick> ticks_;
  std::vector<BacktestTradeRecord> trade_log_;
  std::vector<double> equity_;
  std::vector<std::int64_t> latencies_ns_;
};

}  // namespace hft
