#include "hft/strategy/strategies/market_making.hpp"

#include <algorithm>

namespace hft {

MarketMakingStrategy::MarketMakingStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void MarketMakingStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  base_spread_bps_ = get("base_spread_bps", 5.0);
  inventory_skew_ = get("inventory_skew", 0.5);
  order_size_ = get("order_size", 0.5);
  max_inventory_ = get("max_inventory", 10.0);
  vol_mult_ = get("vol_mult", 1.0);
  tick_ = price_from_double(get("tick_size", 0.01));
}

Price MarketMakingStrategy::round_tick(Price p) const {
  if (tick_ <= 0) return p;
  return (p / tick_) * tick_;
}

void MarketMakingStrategy::cancel_quotes(std::vector<StrategySignal>& out) {
  if (bid_oid_) {
    out.push_back(make_cancel(bid_oid_));
    bid_oid_ = 0;
  }
  if (ask_oid_) {
    out.push_back(make_cancel(ask_oid_));
    ask_oid_ = 0;
  }
}

void MarketMakingStrategy::on_fill(const Fill& fill) {
  if (fill.side == Side::Buy) inventory_ += fill.qty;
  else inventory_ -= fill.qty;
  if (fill.client_order_id == bid_oid_) bid_oid_ = 0;
  if (fill.client_order_id == ask_oid_) ask_oid_ = 0;
}

void MarketMakingStrategy::on_timer(std::int64_t now_ns, std::vector<StrategySignal>& out) {
  (void)now_ns;
  (void)out;
}

void MarketMakingStrategy::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid()) return;
  const auto now = feat.last_update_ns ? feat.last_update_ns : now_ns_steady();
  if (now - last_quote_ns_ < min_quote_interval_ns_) return;
  last_quote_ns_ = now;

  const double mid = price_to_double(feat.mid);
  if (mid <= 0) return;

  vol_.update(mid);
  double vol_adj = 1.0;
  if (vol_.ready()) {
    // Widen with realized vol
    vol_adj = 1.0 + vol_mult_ * vol_.value() * 100.0;
  }

  const double inv = qty_to_double(inventory_);
  const double inv_ratio = std::clamp(inv / max_inventory_, -1.0, 1.0);

  // Dynamic half-spread in bps
  double half_spread_bps = 0.5 * base_spread_bps_ * vol_adj;
  // Inventory skew: long → lower bid / ask (want to sell); short → raise both
  const double skew_bps = inventory_skew_ * inv_ratio * base_spread_bps_;

  double bid_px = mid * (1.0 - (half_spread_bps + skew_bps) / 10'000.0);
  double ask_px = mid * (1.0 + (half_spread_bps - skew_bps) / 10'000.0);

  // Don't cross
  const double best_bid = price_to_double(feat.bbo.bid);
  const double best_ask = price_to_double(feat.bbo.ask);
  bid_px = std::min(bid_px, best_bid);
  ask_px = std::max(ask_px, best_ask);
  if (bid_px >= ask_px) {
    bid_px = best_bid;
    ask_px = best_ask;
  }

  Price bid = round_tick(price_from_double(bid_px));
  Price ask = round_tick(price_from_double(ask_px));
  Qty size = qty_from_double(order_size_);

  // Suppress bid if inventory maxed long; suppress ask if maxed short
  const bool allow_bid = inv < max_inventory_;
  const bool allow_ask = inv > -max_inventory_;

  // Requote if price moved
  if (bid != last_bid_ || ask != last_ask_ || !bid_oid_ || !ask_oid_) {
    cancel_quotes(out);
    if (allow_bid && bid > 0) {
      auto sig = make_place(Side::Buy, OrderType::PostOnly, bid, size, "mm_bid");
      sig.order.post_only = true;
      out.push_back(sig);
      last_bid_ = bid;
      // client id assigned later by OM — track via tag on next fill cycle;
      // for simplicity strategies re-cancel all each cycle
    }
    if (allow_ask && ask > 0) {
      auto sig = make_place(Side::Sell, OrderType::PostOnly, ask, size, "mm_ask");
      sig.order.post_only = true;
      out.push_back(sig);
      last_ask_ = ask;
    }
  }
}

}  // namespace hft
