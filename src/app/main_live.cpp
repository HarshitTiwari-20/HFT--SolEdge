#include "hft/core/config.hpp"
#include "hft/core/dotenv.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/core/logger.hpp"
#include "hft/exchange/endpoints.hpp"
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
#include <cmath>
#include <csignal>
#include <iostream>
#include <random>
#include <thread>

namespace {
std::atomic<bool> g_run{true};
void on_signal(int) { g_run.store(false); }

void print_usage(const char* argv0) {
  std::fprintf(stderr,
               "Usage: %s [--config path]\n\n"
               "Modes (YAML):\n"
               "  paper_trading: true  → simulator (no keys)\n"
               "  paper_trading: false → Binance/Coinbase live REST\n"
               "  exchange.testnet     → true=testnet/sandbox, false=mainnet\n"
               "  exchange.name        → binance_futures | coinbase\n\n"
               "Presets under config/:\n"
               "  binance_paper | binance_testnet | binance_mainnet\n"
               "  coinbase_paper | coinbase_sandbox | coinbase_mainnet\n",
               argv0);
}

/// One synthetic book step for paper mode (call from single thread only).
void paper_md_step(hft::SimulatorExchange* sim, hft::MarketDataEngine* md, hft::SymbolId sym,
                   double& px, hft::SeqNum& seq, std::mt19937& rng) {
  std::normal_distribution<double> ret(0.0, 0.00025);
  px *= std::exp(ret(rng));
  px = std::max(1.0, px);

  hft::BookSnapshotEvent snap;
  snap.symbol = sym;
  snap.seq = seq++;
  snap.bid_count = 5;
  snap.ask_count = 5;
  snap.local_ts_ns = hft::now_ns_steady();
  const auto mid = hft::price_from_double(px);
  const auto tick = hft::price_from_double(0.01);
  for (int i = 0; i < 5; ++i) {
    snap.bids[static_cast<std::size_t>(i)] = {
        mid - tick * (i + 1), hft::qty_from_double(5.0 + i), 1};
    snap.asks[static_cast<std::size_t>(i)] = {
        mid + tick * (i + 1), hft::qty_from_double(5.0 + i), 1};
  }
  if (sim) sim->inject_snapshot(snap);
  else if (md) md->on_snapshot(snap);

  if (seq % 3 == 0) {
    hft::TradeTick tr;
    tr.symbol = sym;
    tr.price = mid + ((seq % 6 == 0) ? tick : -tick);
    tr.qty = hft::qty_from_double(0.2);
    tr.aggressor = (seq % 6 == 0) ? hft::Side::Buy : hft::Side::Sell;
    tr.local_ts_ns = hft::now_ns_steady();
    if (sim) sim->inject_trade(tr);
    else if (md) md->on_trade(tr);
  }
  if (sim) sim->match_against_book(sym);
}

}  // namespace

int main(int argc, char** argv) {
  std::string config_path = "config/default.yaml";
  for (int i = 1; i < argc; ++i) {
    std::string a = argv[i];
    if (a == "--config" && i + 1 < argc) config_path = argv[++i];
    else if (a == "-h" || a == "--help") {
      print_usage(argv[0]);
      return 0;
    }
  }

  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  // Load secrets from ./.env (does not override already-exported vars)
  {
    const int n = hft::load_dotenv_auto(false);
    if (n > 0) {
      // Logger not ready yet — print once after init
    }
  }

  hft::Logger::Config log_cfg;
  log_cfg.min_level = hft::LogLevel::Info;
  log_cfg.text_path = "logs/live.log";
  log_cfg.json_path = "logs/live.jsonl";
  log_cfg.enable_console = true;
  log_cfg.enable_text = true;
  log_cfg.enable_json = true;
  hft::Logger::instance().init(log_cfg);

  {
    const int n = hft::load_dotenv(".env", false);
    if (n > 0) {
      HFT_LOG_INFO("Live", "loaded %d vars from .env", n);
    } else if (n == 0) {
      // file missing or empty — fine for paper
    }
  }

  hft::AppConfig cfg = hft::AppConfig::defaults();
  std::string err;
  if (!hft::AppConfig::load_from_file(config_path, cfg, err)) {
    HFT_LOG_WARN("Live", "config load: %s — using defaults", err.c_str());
  }
  hft::apply_exchange_defaults(cfg.exchange, true);

  if (!cfg.engine.paper_trading && cfg.exchange.id == hft::ExchangeId::CoinDCXDeriv) {
    HFT_LOG_FATAL("Live", "CoinDCX is not supported here. Use Binance or Coinbase.");
    return 2;
  }

  HFT_LOG_INFO("Live", "config=%s", config_path.c_str());
  HFT_LOG_INFO("Live", "mode: %s", hft::mode_label(cfg).c_str());
  HFT_LOG_INFO("Live", "rest=%s", cfg.exchange.rest_base.c_str());
  HFT_LOG_INFO("Live", "ws=%s", cfg.exchange.ws_base.c_str());

  hft::register_all_strategies();

  // Single-threaded event pump (poll) — avoids races on books/orders maps.
  hft::EventEngine bus;
  bus.set_busy_poll(false);

  hft::MarketDataEngine md(&bus);
  hft::OrderManager om;
  om.set_event_engine(&bus);
  hft::PositionManager pm;
  om.set_position_manager(&pm);
  hft::RiskEngine risk(cfg.risk);
  hft::ExecutionEngine exec(om, pm, &bus);
  hft::StrategyEngine strategies;

  risk.set_event_engine(&bus);
  risk.set_position_manager(&pm);
  exec.set_risk_gate(&risk);

  std::unique_ptr<hft::IExchangeAdapter> exch;
  std::unique_ptr<hft::SimulatorExchange> sim;

  if (cfg.engine.paper_trading) {
    sim = std::make_unique<hft::SimulatorExchange>();
    sim->configure(cfg.exchange);
    sim->connect();
    sim->set_market_data_engine(&md);
    sim->set_order_callbacks(&om);
    om.set_submit_fn([&](const hft::OrderRequest& r) { return sim->place_order(r); });
    om.set_cancel_fn([&](hft::OrderId c, hft::OrderId e) { return sim->cancel_order(c, e); });
    om.set_replace_fn(
        [&](hft::OrderId c, const hft::OrderRequest& r) { return sim->replace_order(c, r); });
    HFT_LOG_INFO("Live", "PAPER — simulator fills (no API keys)");
  } else {
    const char* k = std::getenv(cfg.exchange.api_key_env.c_str());
    const char* s = std::getenv(cfg.exchange.api_secret_env.c_str());
    if (!k || !*k || !s || !*s) {
      HFT_LOG_FATAL("Live",
                    "REAL mode requires env %s and %s. "
                    "For paper: engine.paper_trading: true",
                    cfg.exchange.api_key_env.c_str(), cfg.exchange.api_secret_env.c_str());
      return 1;
    }
    if (cfg.exchange.id == hft::ExchangeId::CoinbaseDeriv) {
      if (!std::getenv("HFT_API_PASSPHRASE") && !std::getenv("COINBASE_PASSPHRASE")) {
        HFT_LOG_FATAL("Live", "Coinbase requires HFT_API_PASSPHRASE");
        return 1;
      }
    }
    if (!cfg.exchange.testnet) {
      HFT_LOG_WARN("Live", "=== MAINNET / REAL FUNDS === check risk & size");
    }

    exch = hft::make_exchange(cfg.exchange);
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

  const hft::SymbolId primary_sym =
      cfg.symbols.empty() ? hft::SymbolId{1} : cfg.symbols[0].id;

  for (const auto& s : cfg.symbols) {
    md.add_symbol(s.id);
    if (exch) {
      exch->subscribe_book(s.id, s.name);
      exch->subscribe_trades(s.id, s.name);
      exch->request_snapshot(s.id);
    }
    if (sim) sim->subscribe_book(s.id, s.name);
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

  // Do NOT bus.start() — single-threaded poll below.
  strategies.start();

  HFT_LOG_INFO("Live", "running single-threaded loop — Ctrl+C to stop");

  std::mt19937 rng{42};
  double px = 150.0;
  hft::SeqNum seq = 1;
  auto last_mon = std::chrono::steady_clock::now();
  auto last_snap = last_mon;

  while (g_run.load()) {
    if (cfg.engine.paper_trading) {
      paper_md_step(sim.get(), &md, primary_sym, px, seq, rng);
      if (const auto* f = md.features(primary_sym)) {
        risk.on_market(f->spread_bps, f->realized_vol);
        strategies.on_features(*f);
      }
      bus.poll(512);
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    } else {
      // Live: refresh book every ~200ms, drive strategies, poll events
      const auto now = std::chrono::steady_clock::now();
      if (now - last_snap > std::chrono::milliseconds(200)) {
        last_snap = now;
        for (const auto& s : cfg.symbols) {
          if (exch) exch->request_snapshot(s.id);
          if (const auto* f = md.features(s.id)) {
            risk.on_market(f->spread_bps, f->realized_vol);
            strategies.on_features(*f);
          }
        }
      }
      bus.poll(512);
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    const auto now = std::chrono::steady_clock::now();
    if (now - last_mon >= std::chrono::seconds(1)) {
      last_mon = now;
      HFT_LOG_INFO(
          "Monitor",
          "mode=%s equity=%.4f realized=%.4f unrealized=%.4f open_orders=%zu rss_kb=%llu",
          cfg.engine.paper_trading ? "PAPER"
                                   : (cfg.exchange.testnet ? "TESTNET" : "MAINNET"),
          pm.equity(), pm.total_realized_pnl(), pm.total_unrealized_pnl(), om.open_count(),
          static_cast<unsigned long long>(hft::utils::rss_kb()));
      for (const auto& p : pm.all()) {
        HFT_LOG_INFO("Monitor", "pos symbol=%u qty=%.4f avg=%.4f upnl=%.4f",
                     static_cast<unsigned>(p.symbol), hft::qty_to_double(p.qty),
                     hft::price_to_double(p.avg_entry), p.unrealized_pnl);
      }
    }

    if (risk.is_killed()) {
      HFT_LOG_FATAL("Live", "kill switch — cancelling all");
      om.cancel_all();
      break;
    }
  }

  strategies.stop();
  if (exch) exch->disconnect();
  if (sim) sim->disconnect();
  hft::Logger::instance().shutdown();
  return 0;
}
