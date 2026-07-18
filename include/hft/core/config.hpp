#pragma once

#include "hft/core/types.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace hft {

struct RiskConfig {
  double daily_loss_limit{1000.0};
  double max_drawdown{2000.0};
  Qty    max_position{qty_from_double(50.0)};
  Qty    max_inventory{qty_from_double(100.0)};
  double max_exposure_usd{50'000.0};
  double max_order_notional{10'000.0};
  double max_slippage_bps{10.0};
  double min_spread_bps{0.5};
  double max_spread_bps{50.0};
  double max_volatility{0.05};  // 5% realized vol threshold
  bool   kill_switch_on_reject_burst{true};
  int    max_rejects_per_minute{20};
  int    circuit_breaker_cooldown_sec{60};
};

struct StrategyConfig {
  std::string name;
  StrategyId  id{0};
  bool        enabled{true};
  SymbolId    symbol{0};
  std::map<std::string, double> params;
};

struct ExchangeConfig {
  ExchangeId  id{ExchangeId::BinanceFutures};
  std::string name{"binance_futures"};
  std::string rest_base{"https://fapi.binance.com"};
  std::string ws_base{"wss://fstream.binance.com"};
  std::string api_key_env{"HFT_API_KEY"};
  std::string api_secret_env{"HFT_API_SECRET"};
  bool        testnet{true};
  int         heartbeat_sec{15};
  int         reconnect_ms{1000};
  int         max_reconnect_backoff_ms{30'000};
};

struct SymbolConfig {
  SymbolId    id{0};
  std::string name{"SOLUSDC"};
  std::string base{"SOL"};
  std::string quote{"USDC"};
  double      tick_size{0.01};
  double      lot_size{0.001};
  double      min_qty{0.01};
  int         price_decimals{2};
  int         qty_decimals{3};
};

struct EngineConfig {
  bool busy_poll{true};
  int  md_cpu_affinity{-1};
  int  strategy_cpu_affinity{-1};
  int  engine_cpu_affinity{-1};
  bool paper_trading{true};
  std::string log_dir{"logs"};
  std::string log_level{"info"};
};

struct BacktestConfig {
  std::string data_dir{"data"};
  double latency_ms{5.0};
  double slippage_bps{1.0};
  double maker_fee_bps{-0.5};  // rebate possible
  double taker_fee_bps{2.0};
  double funding_rate_8h{0.0001};
  bool   simulate_queue{true};
  bool   partial_fills{true};
  std::int64_t start_ts_ns{0};
  std::int64_t end_ts_ns{0};
};

struct AppConfig {
  EngineConfig   engine;
  RiskConfig     risk;
  ExchangeConfig exchange;
  BacktestConfig backtest;
  std::vector<SymbolConfig>   symbols;
  std::vector<StrategyConfig> strategies;

  /// Load from YAML file. Returns false on parse error.
  static bool load_from_file(const std::string& path, AppConfig& out, std::string& error);

  /// Minimal built-in defaults for SOL/USDC market making + imbalance.
  static AppConfig defaults();
};

}  // namespace hft
