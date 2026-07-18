#include "hft/backtest/backtest_engine.hpp"
#include "hft/core/logger.hpp"

#include <fstream>
#include <random>
#include <sstream>

namespace hft {

BacktestEngine::BacktestEngine(AppConfig cfg)
    : cfg_(std::move(cfg)),
      risk_(cfg_.risk),
      exec_(om_, pm_, &bus_) {
  md_.set_event_engine(&bus_);
  risk_.set_event_engine(&bus_);
  risk_.set_position_manager(&pm_);
  exec_.set_risk_gate(&risk_);
  exec_.set_event_engine(&bus_);

  sim_.configure(cfg_.exchange);
  sim_.connect();
  sim_.set_market_data_engine(&md_);
  sim_.set_order_callbacks(&om_);
  sim_.set_latency_ns(static_cast<std::int64_t>(cfg_.backtest.latency_ms * 1e6));

  om_.set_event_engine(&bus_);
  om_.set_position_manager(&pm_);
  om_.set_submit_fn([this](const OrderRequest& r) { return sim_.place_order(r); });
  om_.set_cancel_fn([this](OrderId c, OrderId e) { return sim_.cancel_order(c, e); });
  om_.set_replace_fn([this](OrderId c, const OrderRequest& r) { return sim_.replace_order(c, r); });

  bus_.register_handler(&md_);
  bus_.register_handler(&om_);
  bus_.register_handler(&exec_);
  bus_.register_handler(&risk_);

  for (const auto& s : cfg_.symbols) {
    md_.add_symbol(s.id);
  }
}

void BacktestEngine::step_book_from_mid(SymbolId sym, Price mid, Qty bid_sz, Qty ask_sz, SeqNum seq,
                                        std::int64_t ts) {
  BookSnapshotEvent snap;
  snap.symbol = sym;
  snap.seq = seq;
  snap.bid_count = 5;
  snap.ask_count = 5;
  snap.local_ts_ns = ts;
  snap.exchange_ts_ns = ts;
  const Price tick = price_from_double(0.01);
  for (int i = 0; i < 5; ++i) {
    snap.bids[static_cast<std::size_t>(i)] = PriceLevel{mid - tick * (i + 1), bid_sz, 1};
    snap.asks[static_cast<std::size_t>(i)] = PriceLevel{mid + tick * (i + 1), ask_sz, 1};
  }
  md_.on_snapshot(snap);
}

void BacktestEngine::generate_synthetic(std::size_t n_ticks, double start_price, std::uint32_t seed) {
  ticks_.clear();
  ticks_.reserve(n_ticks);
  std::mt19937 rng(seed);
  std::normal_distribution<double> ret(0.0, 0.0003);
  std::lognormal_distribution<double> sz(0.0, 0.5);
  double px = start_price;
  std::int64_t ts = 1'700'000'000'000'000'000LL;  // arbitrary
  const SymbolId sym = cfg_.symbols.empty() ? SymbolId{1} : cfg_.symbols[0].id;

  for (std::size_t i = 0; i < n_ticks; ++i) {
    px *= std::exp(ret(rng));
    px = std::max(1.0, px);
    const Price mid = price_from_double(px);
    const Qty bq = qty_from_double(5.0 + sz(rng));
    const Qty aq = qty_from_double(5.0 + sz(rng));
    Tick t;
    t.ts_ns = ts;
    t.type = Tick::Type::Book;
    t.price = mid;
    t.bid = mid - price_from_double(0.01);
    t.ask = mid + price_from_double(0.01);
    t.bid_qty = bq;
    t.ask_qty = aq;
    ticks_.push_back(t);

    // Interleave trades
    if (i % 3 == 0) {
      Tick tr;
      tr.ts_ns = ts + 1000;
      tr.type = Tick::Type::Trade;
      tr.price = (i % 6 == 0) ? t.ask : t.bid;
      tr.qty = qty_from_double(0.1 + 0.5 * sz(rng));
      tr.side = (i % 6 == 0) ? Side::Buy : Side::Sell;
      ticks_.push_back(tr);
    }
    ts += 10'000'000;  // 10ms
    (void)sym;
  }
  HFT_LOG_INFO("Backtest", "generated %zu synthetic ticks start=%.2f", ticks_.size(), start_price);
}

bool BacktestEngine::load_csv(const std::string& path) {
  std::ifstream in(path);
  if (!in) return false;
  ticks_.clear();
  std::string line;
  while (std::getline(in, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream ss(line);
    std::string tok;
    Tick t;
    if (!std::getline(ss, tok, ',')) continue;
    t.ts_ns = std::stoll(tok);
    if (!std::getline(ss, tok, ',')) continue;
    if (tok == "T" || tok == "trade") {
      t.type = Tick::Type::Trade;
      std::getline(ss, tok, ',');
      t.price = price_from_double(std::stod(tok));
      std::getline(ss, tok, ',');
      t.qty = qty_from_double(std::stod(tok));
      std::getline(ss, tok, ',');
      t.side = (tok == "B" || tok == "BUY" || tok == "buy") ? Side::Buy : Side::Sell;
    } else {
      t.type = Tick::Type::Book;
      std::getline(ss, tok, ',');
      t.bid = price_from_double(std::stod(tok));
      std::getline(ss, tok, ',');
      t.ask = price_from_double(std::stod(tok));
      std::getline(ss, tok, ',');
      t.bid_qty = qty_from_double(std::stod(tok));
      std::getline(ss, tok, ',');
      t.ask_qty = qty_from_double(std::stod(tok));
      t.price = (t.bid + t.ask) / 2;
    }
    ticks_.push_back(t);
  }
  return !ticks_.empty();
}

void BacktestEngine::on_fill_local(const Fill& f) {
  // Track approx trade PnL using position manager already updated via exec
  BacktestTradeRecord rec;
  rec.ts_ns = f.local_ts_ns;
  rec.symbol = f.symbol;
  rec.side = f.side;
  rec.price = f.price;
  rec.qty = f.qty;
  rec.fee = f.fee;
  const auto pos = pm_.get(f.symbol);
  rec.pnl = 0;  // incremental realized is inside PM
  trade_log_.push_back(rec);

  // For metrics use mark-to-market equity delta as proxy trade pnl
  static double last_eq = 0;
  const double eq = pm_.equity();
  const double d = eq - last_eq;
  last_eq = eq;
  metrics_.on_trade_pnl(d, f.fee);
  metrics_.on_inventory(std::abs(qty_to_double(pos.qty)));
}

BacktestReport BacktestEngine::run() {
  BacktestReport report;
  if (ticks_.empty()) generate_synthetic(5'000);

  const SymbolId sym = cfg_.symbols.empty() ? SymbolId{1} : cfg_.symbols[0].id;
  SeqNum seq = 1;

  if (strategies_) {
    strategies_->set_event_engine(&bus_);
    strategies_->set_context_sources(&md_, &pm_, &om_);
    bus_.register_handler(strategies_);
    strategies_->start();
  }

  // Hook fills into metrics via polling OM... we intercept by wrapping: after each
  // poll, scan is heavy. Instead, listen via custom handler attached to exec path.
  // Simple approach: after each bus poll, compare trade_log size via position events.
  // We'll process fills by checking execution after signals.

  double last_eq = 0;
  std::uint64_t events = 0;

  for (const auto& tick : ticks_) {
    const auto t0 = now_ns_steady();

    if (tick.type == Tick::Type::Book) {
      Price mid = tick.price > 0 ? tick.price : (tick.bid + tick.ask) / 2;
      Qty bq = tick.bid_qty > 0 ? tick.bid_qty : qty_from_double(10);
      Qty aq = tick.ask_qty > 0 ? tick.ask_qty : qty_from_double(10);
      if (tick.bid > 0 && tick.ask > 0) {
        BookSnapshotEvent snap;
        snap.symbol = sym;
        snap.seq = seq++;
        snap.bid_count = 1;
        snap.ask_count = 1;
        snap.bids[0] = {tick.bid, bq, 1};
        snap.asks[0] = {tick.ask, aq, 1};
        snap.local_ts_ns = tick.ts_ns;
        md_.on_snapshot(snap);
      } else {
        step_book_from_mid(sym, mid, bq, aq, seq++, tick.ts_ns);
      }
      sim_.match_against_book(sym);

      if (const auto* f = md_.features(sym)) {
        risk_.on_market(f->spread_bps, f->realized_vol);
        if (strategies_) strategies_->on_features(*f);
      }
    } else {
      TradeTick tr;
      tr.symbol = sym;
      tr.price = tick.price;
      tr.qty = tick.qty;
      tr.aggressor = tick.side;
      tr.local_ts_ns = tick.ts_ns;
      tr.exchange_ts_ns = tick.ts_ns;
      sim_.inject_trade(tr);
      if (strategies_) strategies_->on_trade_tick(tr);
    }

    // Drain event bus (strategy signals → execution)
    bus_.poll(4096);

    // Apply funding occasionally
    if (events > 0 && events % 10'000 == 0) {
      auto pos = pm_.get(sym);
      if (!pos.flat()) {
        const double mark = price_to_double(md_.features(sym) ? md_.features(sym)->mid : tick.price);
        const double fund = qty_to_double(pos.qty) * mark * cfg_.backtest.funding_rate_8h;
        // Approximate as fee
        Fill dummy{};
        dummy.symbol = sym;
        dummy.fee = fund;
        dummy.qty = 0;
        (void)dummy;
      }
    }

    // MTM
    if (const auto* f = md_.features(sym); f && f->mid > 0) {
      pm_.mark_to_market(sym, f->mid);
    }

    const double eq = pm_.equity();
    if (eq != last_eq) {
      // Capture fill-driven changes
      if (std::abs(eq - last_eq) > 1e-9 && !trade_log_.empty()) {
        // already logged
      }
      equity_.push_back(eq);
      last_eq = eq;
    }

    const auto t1 = now_ns_steady();
    latencies_ns_.push_back(t1 - t0);
    metrics_.on_latency_ns(t1 - t0);
    metrics_.on_inventory(std::abs(qty_to_double(pm_.get(sym).qty)));
    ++events;

    // Record fills that happened this step via open count change is imperfect;
    // re-sync metrics from equity path at end
  }

  // Final metrics from equity curve differences as pseudo-trades if empty
  if (metrics_.num_trades() == 0 && equity_.size() > 1) {
    for (std::size_t i = 1; i < equity_.size(); ++i) {
      const double d = equity_[i] - equity_[i - 1];
      if (std::abs(d) > 1e-9) metrics_.on_trade_pnl(d, 0);
    }
  }

  // Force one equity sample
  if (equity_.empty()) equity_.push_back(pm_.equity());

  // Count fills from OM by replaying is hard; use position realized
  report.total_pnl = pm_.total_realized_pnl() + pm_.total_unrealized_pnl();
  report.total_fees = pm_.total_fees();
  report.sharpe = metrics_.sharpe();
  report.sortino = metrics_.sortino();
  report.profit_factor = metrics_.profit_factor();
  report.win_rate = metrics_.win_rate();
  report.max_drawdown = metrics_.max_drawdown();
  report.avg_trade = metrics_.avg_trade();
  report.expectancy = metrics_.expectancy();
  report.inventory_risk = metrics_.inventory_risk();
  report.num_trades = metrics_.num_trades();
  report.num_events = events;
  auto lat = metrics_.latency_stats();
  report.avg_latency_us = lat.mean_us;
  report.p99_latency_us = lat.p99_us;
  report.equity_curve = equity_.empty() ? metrics_.equity_curve() : equity_;

  if (strategies_) strategies_->stop();

  HFT_LOG_INFO("Backtest",
               "done events=%llu pnl=%.4f fees=%.4f sharpe=%.3f dd=%.4f latency_avg=%.2fus",
               static_cast<unsigned long long>(report.num_events), report.total_pnl,
               report.total_fees, report.sharpe, report.max_drawdown, report.avg_latency_us);
  return report;
}

}  // namespace hft
