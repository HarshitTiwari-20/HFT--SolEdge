#include "hft/backtest/backtest_engine.hpp"
#include "hft/strategy/register_strategies.hpp"
#include "hft/strategy/strategy_engine.hpp"
#include "hft/core/logger.hpp"

#include <cstdio>

int main() {
  hft::Logger::Config log_cfg;
  log_cfg.min_level = hft::LogLevel::Error;
  log_cfg.enable_console = false;
  log_cfg.enable_text = false;
  hft::Logger::instance().init(log_cfg);

  hft::register_all_strategies();
  auto cfg = hft::AppConfig::defaults();

  hft::StrategyEngine se;
  for (const auto& sc : cfg.strategies) {
    if (!sc.enabled) continue;
    auto s = hft::StrategyFactory::instance().create(sc.name, sc.id, sc.symbol);
    if (!s) continue;
    s->configure(sc.params);
    se.add_strategy(std::move(s));
  }

  hft::BacktestEngine bt(cfg);
  bt.set_strategies(se);
  bt.generate_synthetic(1000, 150.0, 7);
  const auto r = bt.run();

  if (r.num_events == 0) {
    std::printf("FAIL: no events\n");
    return 1;
  }
  std::printf("OK events=%llu pnl=%.6f latency_us=%.3f\n",
              static_cast<unsigned long long>(r.num_events), r.total_pnl, r.avg_latency_us);
  hft::Logger::instance().shutdown();
  return 0;
}
