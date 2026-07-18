#include "hft/execution/position_manager.hpp"

#include <cmath>

namespace hft {

void PositionManager::on_fill(const Fill& fill, Price mark_price) {
  auto& pos = positions_[fill.symbol];
  pos.symbol = fill.symbol;

  const Qty signed_qty = (fill.side == Side::Buy) ? fill.qty : -fill.qty;
  const double px = price_to_double(fill.price);
  const double q = qty_to_double(fill.qty);
  pos.fees += fill.fee;

  // Closing / reducing
  if (pos.qty != 0 && ((pos.qty > 0 && signed_qty < 0) || (pos.qty < 0 && signed_qty > 0))) {
    const Qty close_qty = std::min(std::abs(pos.qty), std::abs(signed_qty));
    const double cq = qty_to_double(close_qty);
    const double entry = price_to_double(pos.avg_entry);
    if (pos.qty > 0) {
      pos.realized_pnl += (px - entry) * cq;
    } else {
      pos.realized_pnl += (entry - px) * cq;
    }
  }

  const Qty new_qty = pos.qty + signed_qty;
  if (pos.qty == 0 || (pos.qty > 0 && signed_qty > 0) || (pos.qty < 0 && signed_qty < 0)) {
    // Increasing same direction — update average entry
    const double old_q = std::abs(qty_to_double(pos.qty));
    const double add_q = q;
    const double old_entry = price_to_double(pos.avg_entry);
    if (old_q + add_q > 0) {
      pos.avg_entry = price_from_double((old_entry * old_q + px * add_q) / (old_q + add_q));
    }
  } else if (new_qty == 0) {
    pos.avg_entry = 0;
  } else if ((pos.qty > 0 && new_qty < 0) || (pos.qty < 0 && new_qty > 0)) {
    // Flipped
    pos.avg_entry = fill.price;
  }

  pos.qty = new_qty;
  if (mark_price > 0) mark_to_market(fill.symbol, mark_price);
}

void PositionManager::mark_to_market(SymbolId symbol, Price mark) {
  auto it = positions_.find(symbol);
  if (it == positions_.end()) return;
  auto& pos = it->second;
  if (pos.qty == 0 || pos.avg_entry == 0) {
    pos.unrealized_pnl = 0;
    return;
  }
  const double m = price_to_double(mark);
  const double e = price_to_double(pos.avg_entry);
  const double q = qty_to_double(pos.qty);
  pos.unrealized_pnl = (m - e) * q;  // works for short (q negative)
}

Position PositionManager::get(SymbolId symbol) const {
  auto it = positions_.find(symbol);
  if (it == positions_.end()) {
    Position p;
    p.symbol = symbol;
    return p;
  }
  return it->second;
}

std::vector<Position> PositionManager::all() const {
  std::vector<Position> out;
  out.reserve(positions_.size());
  for (const auto& [_, p] : positions_) out.push_back(p);
  return out;
}

double PositionManager::total_realized_pnl() const {
  double s = 0;
  for (const auto& [_, p] : positions_) s += p.realized_pnl;
  return s;
}

double PositionManager::total_unrealized_pnl() const {
  double s = 0;
  for (const auto& [_, p] : positions_) s += p.unrealized_pnl;
  return s;
}

double PositionManager::total_fees() const {
  double s = 0;
  for (const auto& [_, p] : positions_) s += p.fees;
  return s;
}

Qty PositionManager::net_qty(SymbolId symbol) const {
  return get(symbol).qty;
}

double PositionManager::exposure_usd(SymbolId symbol, Price mark) const {
  return std::abs(qty_to_double(net_qty(symbol)) * price_to_double(mark));
}

void PositionManager::reset() { positions_.clear(); }

}  // namespace hft
