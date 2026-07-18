#include "hft/backtest/backtest_engine.hpp"
#include "hft/core/config.hpp"
#include "hft/core/dotenv.hpp"
#include "hft/core/logger.hpp"
#include "hft/strategy/register_strategies.hpp"
#include "hft/strategy/strategy_engine.hpp"

#include <cstdio>
#include <iostream>
#include <string>

static void print_usage(const char* argv0) {
  std::fprintf(stderr,
               "Usage: %s [--config path] [--data path] [--ticks N] [--seed N]\n",
               argv0);
}

int main(int argc, char** argv) {
  std::string config_path = "config/default.yaml";
  std::string data_path;
  std::size_t ticks = 5000;
  std::uint32_t seed = 42;

  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--config" && i + 1 < argc) config_path = argv[++i];
    else if (a == "--data" && i + 1 < argc) data_path = argv[++i];
    else if (a == "--ticks" && i + 1 < argc) ticks = static_cast<std::size_t>(std::stoul(argv[++i]));
    else if (a == "--seed" && i + 1 < argc) seed = static_cast<std::uint32_t>(std::stoul(argv[++i]));
    else if (a == "-h" || a == "--help") {
      print_usage(argv[0]);
      return 0;
    }
  }

  (void)hft::load_dotenv(".env", false);

  hft::Logger::Config log_cfg;
  log_cfg.min_level = hft::LogLevel::Info;
  log_cfg.text_path = "logs/backtest.log";
  log_cfg.csv_path = "logs/backtest.csv";
  log_cfg.enable_console = true;
  log_cfg.enable_text = true;
  log_cfg.enable_csv = true;
  hft::Logger::instance().init(log_cfg);

  hft::AppConfig cfg;
  std::string err;
  if (!hft::AppConfig::load_from_file(config_path, cfg, err)) {
    HFT_LOG_WARN("App", "config load failed (%s), using defaults", err.c_str());
    cfg = hft::AppConfig::defaults();
  }

  hft::register_all_strategies();

  hft::StrategyEngine se;
  for (const auto& sc : cfg.strategies) {
    if (!sc.enabled) continue;
    auto strat = hft::StrategyFactory::instance().create(sc.name, sc.id, sc.symbol);
    if (!strat) {
      HFT_LOG_WARN("App", "unknown strategy %s", sc.name.c_str());
      continue;
    }
    strat->configure(sc.params);
    se.add_strategy(std::move(strat));
  }

  hft::BacktestEngine bt(cfg);
  bt.set_strategies(se);

  if (!data_path.empty()) {
    if (!bt.load_csv(data_path)) {
      HFT_LOG_ERROR("App", "failed to load data %s — generating synthetic", data_path.c_str());
      bt.generate_synthetic(ticks, 150.0, seed);
    }
  } else {
    bt.generate_synthetic(ticks, 150.0, seed);
  }

  const auto report = bt.run();

  std::cout << "\n========== BACKTEST REPORT ==========\n"
            << "Events:          " << report.num_events << "\n"
            << "Trades (metrics):" << report.num_trades << "\n"
            << "Total PnL:       " << report.total_pnl << "\n"
            << "Fees:            " << report.total_fees << "\n"
            << "Sharpe:          " << report.sharpe << "\n"
            << "Sortino:         " << report.sortino << "\n"
            << "Profit Factor:   " << report.profit_factor << "\n"
            << "Win Rate:        " << report.win_rate << "\n"
            << "Max Drawdown:    " << report.max_drawdown << "\n"
            << "Avg Trade:       " << report.avg_trade << "\n"
            << "Expectancy:      " << report.expectancy << "\n"
            << "Inventory Risk:  " << report.inventory_risk << "\n"
            << "Latency avg us:  " << report.avg_latency_us << "\n"
            << "Latency p99 us:  " << report.p99_latency_us << "\n"
            << "=====================================\n";

  hft::Logger::instance().shutdown();
  return 0;
}
