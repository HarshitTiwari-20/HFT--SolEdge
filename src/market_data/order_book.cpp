#include "hft/market_data/order_book.hpp"

namespace hft {

void OrderBook::clear() {
  bids_.clear();
  asks_.clear();
  last_seq_ = 0;
  needs_snapshot_ = true;
}

void OrderBook::set_level(Side side, Price price, Qty qty, std::uint32_t order_count) {
  if (qty <= 0) {
    delete_level(side, price);
    return;
  }
  PriceLevel lvl{price, qty, order_count};
  if (side == Side::Buy) {
    bids_[price] = lvl;
  } else {
    asks_[price] = lvl;
  }
}

void OrderBook::delete_level(Side side, Price price) {
  if (side == Side::Buy) bids_.erase(price);
  else asks_.erase(price);
}

void OrderBook::apply_snapshot(const BookSnapshotEvent& snap) {
  symbol_ = snap.symbol;
  bids_.clear();
  asks_.clear();
  const auto nb = std::min<std::size_t>(snap.bid_count, BookSnapshotEvent::kInlineLevels);
  const auto na = std::min<std::size_t>(snap.ask_count, BookSnapshotEvent::kInlineLevels);
  for (std::size_t i = 0; i < nb; ++i) {
    if (snap.bids[i].qty > 0) bids_[snap.bids[i].price] = snap.bids[i];
  }
  for (std::size_t i = 0; i < na; ++i) {
    if (snap.asks[i].qty > 0) asks_[snap.asks[i].price] = snap.asks[i];
  }
  last_seq_ = snap.seq;
  needs_snapshot_ = false;
}

bool OrderBook::apply_delta(const BookDeltaEvent& delta) {
  if (needs_snapshot_) return false;

  // Sequence validation: expect prev_seq == last_seq_ (Binance-style) or contiguous
  if (delta.prev_seq != 0 && last_seq_ != 0 && delta.prev_seq != last_seq_) {
    // Allow if first_seq is last+1 (some feeds)
    if (delta.first_seq > last_seq_ + 1) {
      needs_snapshot_ = true;
      return false;
    }
  }

  const auto n = std::min<std::size_t>(
      static_cast<std::size_t>(delta.bid_count) + delta.ask_count,
      BookDeltaEvent::kInlineLevels);

  // Levels array: first bid_count are bids, next ask_count are asks (by convention)
  std::size_t idx = 0;
  for (std::uint16_t i = 0; i < delta.bid_count && idx < BookDeltaEvent::kInlineLevels; ++i, ++idx) {
    const auto& lv = delta.levels[idx];
    set_level(Side::Buy, lv.price, lv.qty);
  }
  for (std::uint16_t i = 0; i < delta.ask_count && idx < BookDeltaEvent::kInlineLevels; ++i, ++idx) {
    const auto& lv = delta.levels[idx];
    set_level(Side::Sell, lv.price, lv.qty);
  }
  (void)n;

  if (delta.last_seq != 0) last_seq_ = delta.last_seq;
  return true;
}

std::optional<PriceLevel> OrderBook::best_bid() const {
  if (bids_.empty()) return std::nullopt;
  return bids_.begin()->second;
}

std::optional<PriceLevel> OrderBook::best_ask() const {
  if (asks_.empty()) return std::nullopt;
  return asks_.begin()->second;
}

Bbo OrderBook::bbo() const {
  Bbo b;
  b.symbol = symbol_;
  b.seq = last_seq_;
  if (auto bb = best_bid()) {
    b.bid = bb->price;
    b.bid_qty = bb->qty;
  }
  if (auto ba = best_ask()) {
    b.ask = ba->price;
    b.ask_qty = ba->qty;
  }
  return b;
}

Price OrderBook::mid_price() const {
  const auto b = bbo();
  if (!b.valid()) return 0;
  return b.mid();
}

Price OrderBook::spread() const {
  const auto b = bbo();
  if (!b.valid()) return 0;
  return b.spread();
}

double OrderBook::spread_bps() const {
  const auto m = mid_price();
  if (m <= 0) return 0;
  return 10'000.0 * static_cast<double>(spread()) / static_cast<double>(m);
}

Price OrderBook::microprice() const {
  const auto b = bbo();
  if (!b.valid()) return 0;
  const auto den = b.bid_qty + b.ask_qty;
  if (den <= 0) return b.mid();
  // (ask * bid_qty + bid * ask_qty) / (bid_qty + ask_qty)
  const auto num = b.ask * b.bid_qty + b.bid * b.ask_qty;
  return static_cast<Price>(num / den);
}

Price OrderBook::weighted_mid(std::size_t levels) const {
  double bid_px_vol = 0, bid_vol = 0;
  double ask_px_vol = 0, ask_vol = 0;
  std::size_t i = 0;
  for (const auto& [px, lv] : bids_) {
    if (i++ >= levels) break;
    const double q = qty_to_double(lv.qty);
    bid_px_vol += price_to_double(px) * q;
    bid_vol += q;
  }
  i = 0;
  for (const auto& [px, lv] : asks_) {
    if (i++ >= levels) break;
    const double q = qty_to_double(lv.qty);
    ask_px_vol += price_to_double(px) * q;
    ask_vol += q;
  }
  if (bid_vol + ask_vol <= 0) return mid_price();
  const double wmid = (bid_px_vol + ask_px_vol) / (bid_vol + ask_vol);
  return price_from_double(wmid);
}

double OrderBook::imbalance(std::size_t levels) const {
  const double bv = qty_to_double(bid_volume(levels));
  const double av = qty_to_double(ask_volume(levels));
  const double den = bv + av;
  if (den <= 0) return 0;
  return (bv - av) / den;
}

Price OrderBook::vwap(Side side, std::size_t levels) const {
  double px_vol = 0, vol = 0;
  std::size_t i = 0;
  if (side == Side::Buy) {
    for (const auto& [px, lv] : bids_) {
      if (i++ >= levels) break;
      const double q = qty_to_double(lv.qty);
      px_vol += price_to_double(px) * q;
      vol += q;
    }
  } else {
    for (const auto& [px, lv] : asks_) {
      if (i++ >= levels) break;
      const double q = qty_to_double(lv.qty);
      px_vol += price_to_double(px) * q;
      vol += q;
    }
  }
  if (vol <= 0) return 0;
  return price_from_double(px_vol / vol);
}

Qty OrderBook::bid_volume(std::size_t levels) const {
  Qty v = 0;
  std::size_t i = 0;
  for (const auto& [px, lv] : bids_) {
    (void)px;
    if (i++ >= levels) break;
    v += lv.qty;
  }
  return v;
}

Qty OrderBook::ask_volume(std::size_t levels) const {
  Qty v = 0;
  std::size_t i = 0;
  for (const auto& [px, lv] : asks_) {
    (void)px;
    if (i++ >= levels) break;
    v += lv.qty;
  }
  return v;
}

Qty OrderBook::queue_ahead(Side side, Price price) const {
  Qty ahead = 0;
  if (side == Side::Buy) {
    // Better prices (higher) are ahead; same price = full size ahead (conservative)
    for (const auto& [px, lv] : bids_) {
      if (px > price) ahead += lv.qty;
      else if (px == price) {
        ahead += lv.qty;
        break;
      } else break;
    }
  } else {
    for (const auto& [px, lv] : asks_) {
      if (px < price) ahead += lv.qty;
      else if (px == price) {
        ahead += lv.qty;
        break;
      } else break;
    }
  }
  return ahead;
}

void OrderBook::top_bids(std::size_t n, std::vector<PriceLevel>& out) const {
  out.clear();
  out.reserve(n);
  for (const auto& [px, lv] : bids_) {
    (void)px;
    if (out.size() >= n) break;
    out.push_back(lv);
  }
}

void OrderBook::top_asks(std::size_t n, std::vector<PriceLevel>& out) const {
  out.clear();
  out.reserve(n);
  for (const auto& [px, lv] : asks_) {
    (void)px;
    if (out.size() >= n) break;
    out.push_back(lv);
  }
}

}  // namespace hft
