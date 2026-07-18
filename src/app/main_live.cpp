#include "hft/core/config.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/core/logger.hpp"
#include "hft/exchange/exchange_adapter.hpp"
#include "hft/execution/execution_engine.hpp"
#include "hft/execution/order_manager.hpp"
#include "hft/execution/position_manager.hpp"
#include "hft/market_data/market_data_engine.hpp"
#include "hft/risk/risk_engine.hpp"
#include "hft/strategy/register_strategies.hpp"
#include "hft/strategy/strategy_engine.hpp"
#include "hft/utils/cpu.hpp"

#include <atomic>
#include <csignal>
#include <iostream>
#include <thread>

namespace {
std::atomic<bool> g_run{true};
void on_signal(int) { g_run.store(false); }
}  // namespace

int main(int argc, char** argv) {
  std::string config_path = "config/default.yaml";
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--config" && i + 1 < argc) config_path = argv[++i];
  }

  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  hft::Logger::Config log_cfg;
  log_cfg.min_level = hft::LogLevel::Info;
  log_cfg.text_path = "logs/live.log";
  log_cfg.json_path = "logs/live.jsonl";
  log_cfg.enable_console = true;
  log_cfg.enable_text = true;
  log_cfg.enable_json = true;
  hft::Logger::instance().init(log_cfg);

  hft::AppConfig cfg = hft::AppConfig::defaults();
  std::string err;
  (void)hft::AppConfig::load_from_file(config_path, cfg, err);

  hft::register_all_strategies();

  hft::EventEngine bus;
  bus.set_busy_poll(cfg.engine.busy_poll);
  bus.set_cpu_affinity(cfg.engine.engine_cpu_affinity);

  hft::MarketDataEngine md(&bus);
  hft::OrderManager om;
  hft::PositionManager pm;
  hft::RiskEngine risk(cfg.risk);
  hft::ExecutionEngine exec(om, pm, &bus);
  hft::StrategyEngine strategies;

  risk.set_event_engine(&bus);
  risk.set_position_manager(&pm);
  exec.set_risk_gate(&risk);

  // Paper by default: simulator. Live exchange when paper_trading=false.
  std::unique_ptr<hft::IExchangeAdapter> exch;
  std::unique_ptr<hft::SimulatorExchange> sim;
  if (cfg.engine.paper_trading) {
    sim = std::make_unique<hft::SimulatorExchange>();
    exch = nullptr;
    sim->configure(cfg.exchange);
    sim->connect();
    sim->set_market_data_engine(&md);
    sim->set_order_callbacks(&om);
    om.set_submit_fn([&](const hft::OrderRequest& r) { return sim->place_order(r); });
    om.set_cancel_fn([&](hft::OrderId c, hft::OrderId e) { return sim->cancel_order(c, e); });
    om.set_replace_fn(
        [&](hft::OrderId c, const hft::OrderRequest& r) { return sim->replace_order(c, r); });
  } else {
    exch = hft::make_exchange(cfg.exchange.id);
    exch->configure(cfg.exchange);
    if (!exch->connect()) {
      HFT_LOG_FATAL("Live", "exchange connect failed");
      return 1;
    }
    exch->set_market_data_engine(&md);
    exch->set_order_callbacks(&om);
    om.set_submit_fn([&](const hft::OrderRequest& r) { return exch->place_order(r); });
    om.set_cancel_fn([&](hft::OrderId c, hft::OrderId e) { return exch->cancel_order(c, e); });
    om.set_replace_fn(
        [&](hft::OrderId c, const hft::OrderRequest& r) { return exch->replace_order(c, r); });
  }

  for (const auto& s : cfg.symbols) {
    md.add_symbol(s.id);
    if (exch) {
      exch->subscribe_book(s.id, s.name);
      exch->subscribe_trades(s.id, s.name);
      exch->request_snapshot(s.id);
    }
  }

  for (const auto& sc : cfg.strategies) {
    if (!sc.enabled) continue;
    auto st = hft::StrategyFactory::instance().create(sc.name, sc.id, sc.symbol);
    if (!st) continue;
    st->configure(sc.params);
    strategies.add_strategy(std::move(st));
  }
  strategies.set_event_engine(&bus);
  strategies.set_context_sources(&md, &pm, &om);

  bus.register_handler(&md);
  bus.register_handler(&om);
  bus.register_handler(&exec);
  bus.register_handler(&risk);
  bus.register_handler(&strategies);

  bus.start();
  strategies.start();

  HFT_LOG_INFO("Live", "running paper=%d exchange=%s — Ctrl+C to stop",
               cfg.engine.paper_trading ? 1 : 0,
               cfg.exchange.name.c_str());

  // Monitoring loop
  while (g_run.load()) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    const auto pos = pm.all();
    double eq = pm.equity();
    HFT_LOG_INFO("Monitor", "equity=%.4f realized=%.4f unrealized=%.4f open_orders=%zu rss_kb=%llu",
                 eq, pm.total_realized_pnl(), pm.total_unrealized_pnl(), om.open_count(),
                 static_cast<unsigned long long>(hft::utils::rss_kb()));
    for (const auto& p : pos) {
      HFT_LOG_INFO("Monitor", "pos symbol=%u qty=%.4f avg=%.4f upnl=%.4f",
                   static_cast<unsigned>(p.symbol), hft::qty_to_double(p.qty),
                   hft::price_to_double(p.avg_entry), p.unrealized_pnl);
    }
    if (risk.is_killed()) {
      HFT_LOG_FATAL("Live", "kill switch — cancelling all and exiting");
      om.cancel_all();
      break;
    }
  }

  strategies.stop();
  bus.stop();
  if (exch) exch->disconnect();
  if (sim) sim->disconnect();
  hft::Logger::instance().shutdown();
  return 0;
}
