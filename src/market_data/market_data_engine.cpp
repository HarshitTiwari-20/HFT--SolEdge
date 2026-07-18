#include "hft/market_data/market_data_engine.hpp"
#include "hft/core/logger.hpp"

namespace hft {

MarketDataEngine::MarketDataEngine(EventEngine* bus) : bus_(bus) {}

void MarketDataEngine::add_symbol(SymbolId id) {
  if (books_.count(id)) return;
  books_[id] = std::make_unique<OrderBook>(id);
  features_[id] = MarketFeatures{};
  features_[id].symbol = id;
  vwaps_.emplace(id, indicators::VWAP(500));
  vols_.emplace(id, indicators::RealizedVolatility(100));
  flows_.emplace(id, indicators::OrderFlowDelta{});
}

OrderBook* MarketDataEngine::book(SymbolId id) {
  auto it = books_.find(id);
  return it == books_.end() ? nullptr : it->second.get();
}

const OrderBook* MarketDataEngine::book(SymbolId id) const {
  auto it = books_.find(id);
  return it == books_.end() ? nullptr : it->second.get();
}

const MarketFeatures* MarketDataEngine::features(SymbolId id) const {
  auto it = features_.find(id);
  return it == features_.end() ? nullptr : &it->second;
}

void MarketDataEngine::on_snapshot(const BookSnapshotEvent& snap) {
  add_symbol(snap.symbol);
  books_[snap.symbol]->apply_snapshot(snap);
  ++updates_;
  recompute_features(snap.symbol, snap.local_ts_ns ? snap.local_ts_ns : now_ns_steady());
  publish_bbo(snap.symbol);
}

void MarketDataEngine::on_delta(const BookDeltaEvent& delta) {
  add_symbol(delta.symbol);
  auto* bk = books_[delta.symbol].get();
  if (!bk->apply_delta(delta)) {
    ++gaps_;
    HFT_LOG_WARN("MarketData", "sequence gap symbol=%u last_seq — requesting snapshot",
                 static_cast<unsigned>(delta.symbol));
    if (snapshot_req_) snapshot_req_(delta.symbol);
    return;
  }
  ++updates_;
  recompute_features(delta.symbol, delta.local_ts_ns ? delta.local_ts_ns : now_ns_steady());
  publish_bbo(delta.symbol);
}

void MarketDataEngine::on_trade(const TradeTick& trade) {
  add_symbol(trade.symbol);
  const double px = price_to_double(trade.price);
  const double qty = qty_to_double(trade.qty);
  auto& vwap = vwaps_.at(trade.symbol);
  auto& vol = vols_.at(trade.symbol);
  auto& flow = flows_.at(trade.symbol);
  vwap.update(px, qty);
  vol.update(px);
  flow.on_trade(trade.aggressor, qty);

  auto& f = features_[trade.symbol];
  f.vwap = vwap.value();
  f.realized_vol = vol.value();
  f.ofi_delta = flow.delta();
  f.cvd = flow.cvd();
  f.last_update_ns = trade.local_ts_ns ? trade.local_ts_ns : now_ns_steady();
  ++updates_;

  if (bus_) {
    Event e = Event::make(EventType::Trade);
    e.payload.trade.tick = trade;
    (void)bus_->publish(e);
  }
}

void MarketDataEngine::on_bbo(const Bbo& bbo) {
  add_symbol(bbo.symbol);
  auto& f = features_[bbo.symbol];
  f.bbo = bbo;
  f.mid = bbo.mid();
  f.spread = bbo.spread();
  f.micro = price_from_double(indicators::microprice(
      price_to_double(bbo.bid), price_to_double(bbo.ask),
      qty_to_double(bbo.bid_qty), qty_to_double(bbo.ask_qty)));
  if (f.mid > 0) {
    f.spread_bps = 10'000.0 * static_cast<double>(f.spread) / static_cast<double>(f.mid);
  }
  f.last_update_ns = bbo.local_ts_ns ? bbo.local_ts_ns : now_ns_steady();
}

void MarketDataEngine::on_event(const Event& event) {
  switch (event.type) {
    case EventType::BookSnapshot:
      on_snapshot(event.payload.book_snapshot);
      break;
    case EventType::BookDelta:
      on_delta(event.payload.book_delta);
      break;
    case EventType::Trade:
      on_trade(event.payload.trade.tick);
      break;
    case EventType::BboUpdate:
      on_bbo(event.payload.bbo.bbo);
      break;
    default:
      break;
  }
}

void MarketDataEngine::recompute_features(SymbolId id, std::int64_t ts_ns) {
  auto* bk = book(id);
  if (!bk) return;
  auto& f = features_[id];
  f.symbol = id;
  f.bbo = bk->bbo();
  f.mid = bk->mid_price();
  f.micro = bk->microprice();
  f.weighted_mid = bk->weighted_mid(5);
  f.spread = bk->spread();
  f.spread_bps = bk->spread_bps();
  f.imbalance = bk->imbalance(5);
  if (auto it = vwaps_.find(id); it != vwaps_.end() && it->second.ready()) f.vwap = it->second.value();
  if (auto it = vols_.find(id); it != vols_.end() && it->second.ready()) f.realized_vol = it->second.value();
  if (auto it = flows_.find(id); it != flows_.end()) {
    f.ofi_delta = it->second.delta();
    f.cvd = it->second.cvd();
  }
  f.last_update_ns = ts_ns;
}

void MarketDataEngine::publish_bbo(SymbolId id) {
  if (!bus_) return;
  const auto* f = features(id);
  if (!f || !f->bbo.valid()) return;
  Event e = Event::make(EventType::BboUpdate);
  e.payload.bbo.bbo = f->bbo;
  e.payload.bbo.bbo.local_ts_ns = f->last_update_ns;
  (void)bus_->publish(e);
}

}  // namespace hft
