#include "hft/core/config.hpp"
#include "hft/core/logger.hpp"

#include <cctype>
#include <fstream>
#include <sstream>

namespace hft {
namespace {

// Minimal YAML subset parser sufficient for our config files.
// Supports: key: value, nested maps via indentation, lists with "- "
// Not a full YAML implementation — production deploys may swap yaml-cpp.

std::string trim(std::string s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  // strip quotes
  if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') ||
                        (s.front() == '\'' && s.back() == '\''))) {
    s = s.substr(1, s.size() - 2);
  }
  // strip inline comments
  bool in_q = false;
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '"' || s[i] == '\'') in_q = !in_q;
    if (!in_q && s[i] == '#') {
      s = s.substr(0, i);
      while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
      break;
    }
  }
  return s;
}

int indent_of(const std::string& line) {
  int n = 0;
  for (char c : line) {
    if (c == ' ') ++n;
    else if (c == '\t') n += 2;
    else break;
  }
  return n;
}

bool parse_bool(const std::string& v, bool& out) {
  if (v == "true" || v == "True" || v == "yes" || v == "1") { out = true; return true; }
  if (v == "false" || v == "False" || v == "no" || v == "0") { out = false; return true; }
  return false;
}

LogLevel parse_log_level(const std::string& s) {
  if (s == "trace") return LogLevel::Trace;
  if (s == "debug") return LogLevel::Debug;
  if (s == "info") return LogLevel::Info;
  if (s == "warn" || s == "warning") return LogLevel::Warn;
  if (s == "error") return LogLevel::Error;
  return LogLevel::Info;
}

ExchangeId parse_exchange(const std::string& s) {
  if (s.find("coinbase") != std::string::npos) return ExchangeId::CoinbaseDeriv;
  if (s.find("coindcx") != std::string::npos || s.find("coin_dcx") != std::string::npos)
    return ExchangeId::CoinDCXDeriv;
  if (s.find("sim") != std::string::npos) return ExchangeId::Simulator;
  return ExchangeId::BinanceFutures;
}

}  // namespace

// Forward declare LogLevel usage from logger — avoid circular include in header
// by reusing string only in defaults path.
AppConfig AppConfig::defaults() {
  AppConfig c;
  c.engine.paper_trading = true;
  c.engine.busy_poll = true;
  c.engine.log_level = "info";
  c.engine.log_dir = "logs";

  c.exchange.id = ExchangeId::BinanceFutures;
  c.exchange.name = "binance_futures";
  c.exchange.testnet = true;
  c.exchange.rest_base = "https://testnet.binancefuture.com";
  c.exchange.ws_base = "wss://stream.binancefuture.com";

  SymbolConfig sol;
  sol.id = 1;
  sol.name = "SOLUSDC";
  sol.base = "SOL";
  sol.quote = "USDC";
  sol.tick_size = 0.01;
  sol.lot_size = 0.01;
  sol.min_qty = 0.01;
  sol.price_decimals = 2;
  sol.qty_decimals = 2;
  c.symbols.push_back(sol);

  c.risk.daily_loss_limit = 500.0;
  c.risk.max_drawdown = 1000.0;
  c.risk.max_position = qty_from_double(20.0);
  c.risk.max_inventory = qty_from_double(40.0);
  c.risk.max_exposure_usd = 20'000.0;

  StrategyConfig mm;
  mm.name = "market_making";
  mm.id = 1;
  mm.enabled = true;
  mm.symbol = 1;
  mm.params["base_spread_bps"] = 5.0;
  mm.params["inventory_skew"] = 0.5;
  mm.params["order_size"] = 0.5;
  mm.params["vol_lookback"] = 100;
  mm.params["max_inventory"] = 10.0;
  c.strategies.push_back(mm);

  StrategyConfig imb;
  imb.name = "order_book_imbalance";
  imb.id = 2;
  imb.enabled = true;
  imb.symbol = 1;
  imb.params["imbalance_threshold"] = 0.3;
  imb.params["order_size"] = 0.2;
  imb.params["levels"] = 5;
  c.strategies.push_back(imb);

  StrategyConfig micro;
  micro.name = "microprice";
  micro.id = 3;
  micro.enabled = false;
  micro.symbol = 1;
  micro.params["divergence_bps"] = 2.0;
  micro.params["order_size"] = 0.2;
  c.strategies.push_back(micro);

  StrategyConfig mom;
  mom.name = "momentum_ignition";
  mom.id = 4;
  mom.enabled = false;
  mom.symbol = 1;
  mom.params["burst_volume"] = 50.0;
  mom.params["window_ms"] = 500;
  mom.params["order_size"] = 0.3;
  c.strategies.push_back(mom);

  StrategyConfig mr;
  mr.name = "mean_reversion";
  mr.id = 5;
  mr.enabled = false;
  mr.symbol = 1;
  mr.params["zscore_entry"] = 2.0;
  mr.params["zscore_exit"] = 0.5;
  mr.params["vwap_window"] = 200;
  mr.params["order_size"] = 0.25;
  c.strategies.push_back(mr);

  StrategyConfig trend;
  trend.name = "trend_following";
  trend.id = 6;
  trend.enabled = false;
  trend.symbol = 1;
  trend.params["ema_fast"] = 20;
  trend.params["ema_slow"] = 50;
  trend.params["order_size"] = 0.25;
  c.strategies.push_back(trend);

  StrategyConfig liq;
  liq.name = "liquidity_detection";
  liq.id = 7;
  liq.enabled = false;
  liq.symbol = 1;
  liq.params["wall_multiplier"] = 5.0;
  liq.params["order_size"] = 0.2;
  c.strategies.push_back(liq);

  StrategyConfig sa;
  sa.name = "stat_arb";
  sa.id = 8;
  sa.enabled = false;
  sa.symbol = 1;
  sa.params["zscore_entry"] = 2.0;
  sa.params["lookback"] = 500;
  c.strategies.push_back(sa);

  StrategyConfig vp;
  vp.name = "volume_profile";
  vp.id = 9;
  vp.enabled = false;
  vp.symbol = 1;
  vp.params["bins"] = 50;
  vp.params["order_size"] = 0.2;
  c.strategies.push_back(vp);

  StrategyConfig of;
  of.name = "order_flow";
  of.id = 10;
  of.enabled = false;
  of.symbol = 1;
  of.params["delta_threshold"] = 20.0;
  of.params["order_size"] = 0.2;
  c.strategies.push_back(of);

  c.backtest.latency_ms = 5.0;
  c.backtest.slippage_bps = 1.0;
  c.backtest.taker_fee_bps = 2.0;
  c.backtest.maker_fee_bps = -0.5;

  return c;
}

bool AppConfig::load_from_file(const std::string& path, AppConfig& out, std::string& error) {
  std::ifstream in(path);
  if (!in) {
    error = "cannot open config: " + path;
    return false;
  }

  out = defaults();

  std::string line;
  std::string section;
  std::string list_item_key;
  StrategyConfig* current_strategy = nullptr;
  SymbolConfig* current_symbol = nullptr;
  bool in_strategy_params = false;

  auto ensure_strategy = [&]() -> StrategyConfig& {
    if (!current_strategy) {
      out.strategies.push_back({});
      current_strategy = &out.strategies.back();
    }
    return *current_strategy;
  };

  // If loading file, replace default strategies/symbols when lists appear
  bool strategies_reset = false;
  bool symbols_reset = false;

  while (std::getline(in, line)) {
    if (line.empty()) continue;
    const int ind = indent_of(line);
    std::string content = trim(line);
    if (content.empty() || content[0] == '#') continue;

    // List item
    if (content[0] == '-' && (content.size() == 1 || content[1] == ' ')) {
      std::string rest = content.size() > 1 ? trim(content.substr(1)) : "";
      if (section == "strategies") {
        if (!strategies_reset) {
          out.strategies.clear();
          strategies_reset = true;
        }
        out.strategies.push_back({});
        current_strategy = &out.strategies.back();
        in_strategy_params = false;
        if (!rest.empty() && rest.find(':') != std::string::npos) {
          auto pos = rest.find(':');
          auto k = trim(rest.substr(0, pos));
          auto v = trim(rest.substr(pos + 1));
          if (k == "name") current_strategy->name = v;
          else if (k == "id") current_strategy->id = static_cast<StrategyId>(std::stoul(v));
          else if (k == "enabled") { bool b; if (parse_bool(v, b)) current_strategy->enabled = b; }
          else if (k == "symbol") current_strategy->symbol = static_cast<SymbolId>(std::stoul(v));
        }
      } else if (section == "symbols") {
        if (!symbols_reset) {
          out.symbols.clear();
          symbols_reset = true;
        }
        out.symbols.push_back({});
        current_symbol = &out.symbols.back();
        if (!rest.empty() && rest.find(':') != std::string::npos) {
          auto pos = rest.find(':');
          auto k = trim(rest.substr(0, pos));
          auto v = trim(rest.substr(pos + 1));
          if (k == "name") current_symbol->name = v;
          else if (k == "id") current_symbol->id = static_cast<SymbolId>(std::stoul(v));
        }
      }
      continue;
    }

    auto colon = content.find(':');
    if (colon == std::string::npos) continue;
    std::string key = trim(content.substr(0, colon));
    std::string val = trim(content.substr(colon + 1));

    // Top-level section
    if (ind == 0 && val.empty()) {
      section = key;
      current_strategy = nullptr;
      current_symbol = nullptr;
      in_strategy_params = false;
      continue;
    }

    if (section == "engine") {
      if (key == "busy_poll") parse_bool(val, out.engine.busy_poll);
      else if (key == "paper_trading") parse_bool(val, out.engine.paper_trading);
      else if (key == "md_cpu_affinity") out.engine.md_cpu_affinity = std::stoi(val);
      else if (key == "strategy_cpu_affinity") out.engine.strategy_cpu_affinity = std::stoi(val);
      else if (key == "engine_cpu_affinity") out.engine.engine_cpu_affinity = std::stoi(val);
      else if (key == "log_dir") out.engine.log_dir = val;
      else if (key == "log_level") out.engine.log_level = val;
    } else if (section == "risk") {
      if (key == "daily_loss_limit") out.risk.daily_loss_limit = std::stod(val);
      else if (key == "max_drawdown") out.risk.max_drawdown = std::stod(val);
      else if (key == "max_position") out.risk.max_position = qty_from_double(std::stod(val));
      else if (key == "max_inventory") out.risk.max_inventory = qty_from_double(std::stod(val));
      else if (key == "max_exposure_usd") out.risk.max_exposure_usd = std::stod(val);
      else if (key == "max_order_notional") out.risk.max_order_notional = std::stod(val);
      else if (key == "max_slippage_bps") out.risk.max_slippage_bps = std::stod(val);
      else if (key == "min_spread_bps") out.risk.min_spread_bps = std::stod(val);
      else if (key == "max_spread_bps") out.risk.max_spread_bps = std::stod(val);
      else if (key == "max_volatility") out.risk.max_volatility = std::stod(val);
      else if (key == "max_rejects_per_minute") out.risk.max_rejects_per_minute = std::stoi(val);
      else if (key == "circuit_breaker_cooldown_sec")
        out.risk.circuit_breaker_cooldown_sec = std::stoi(val);
    } else if (section == "exchange") {
      if (key == "name") {
        out.exchange.name = val;
        out.exchange.id = parse_exchange(val);
      } else if (key == "rest_base") out.exchange.rest_base = val;
      else if (key == "ws_base") out.exchange.ws_base = val;
      else if (key == "testnet") parse_bool(val, out.exchange.testnet);
      else if (key == "heartbeat_sec") out.exchange.heartbeat_sec = std::stoi(val);
      else if (key == "reconnect_ms") out.exchange.reconnect_ms = std::stoi(val);
      else if (key == "api_key_env") out.exchange.api_key_env = val;
      else if (key == "api_secret_env") out.exchange.api_secret_env = val;
    } else if (section == "backtest") {
      if (key == "data_dir") out.backtest.data_dir = val;
      else if (key == "latency_ms") out.backtest.latency_ms = std::stod(val);
      else if (key == "slippage_bps") out.backtest.slippage_bps = std::stod(val);
      else if (key == "maker_fee_bps") out.backtest.maker_fee_bps = std::stod(val);
      else if (key == "taker_fee_bps") out.backtest.taker_fee_bps = std::stod(val);
      else if (key == "funding_rate_8h") out.backtest.funding_rate_8h = std::stod(val);
      else if (key == "simulate_queue") parse_bool(val, out.backtest.simulate_queue);
      else if (key == "partial_fills") parse_bool(val, out.backtest.partial_fills);
    } else if (section == "strategies" && current_strategy) {
      if (key == "params" && val.empty()) {
        in_strategy_params = true;
      } else if (in_strategy_params) {
        current_strategy->params[key] = std::stod(val);
      } else if (key == "name") current_strategy->name = val;
      else if (key == "id") current_strategy->id = static_cast<StrategyId>(std::stoul(val));
      else if (key == "enabled") { bool b; if (parse_bool(val, b)) current_strategy->enabled = b; }
      else if (key == "symbol") current_strategy->symbol = static_cast<SymbolId>(std::stoul(val));
    } else if (section == "symbols" && current_symbol) {
      if (key == "name") current_symbol->name = val;
      else if (key == "id") current_symbol->id = static_cast<SymbolId>(std::stoul(val));
      else if (key == "base") current_symbol->base = val;
      else if (key == "quote") current_symbol->quote = val;
      else if (key == "tick_size") current_symbol->tick_size = std::stod(val);
      else if (key == "lot_size") current_symbol->lot_size = std::stod(val);
      else if (key == "min_qty") current_symbol->min_qty = std::stod(val);
      else if (key == "price_decimals") current_symbol->price_decimals = std::stoi(val);
      else if (key == "qty_decimals") current_symbol->qty_decimals = std::stoi(val);
    }
  }

  (void)parse_log_level;
  (void)ensure_strategy;
  return true;
}

}  // namespace hft
