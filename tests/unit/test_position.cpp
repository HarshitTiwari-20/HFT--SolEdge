#include "hft/execution/position_manager.hpp"
#include <cmath>

int test_position() {
  hft::PositionManager pm;
  hft::Fill f;
  f.symbol = 1;
  f.side = hft::Side::Buy;
  f.price = hft::price_from_double(100);
  f.qty = hft::qty_from_double(2);
  f.fee = 0.1;
  pm.on_fill(f);

  auto p = pm.get(1);
  if (p.qty != f.qty) return 1;

  // Sell 1 — realize PnL
  f.side = hft::Side::Sell;
  f.price = hft::price_from_double(110);
  f.qty = hft::qty_from_double(1);
  f.fee = 0.1;
  pm.on_fill(f, hft::price_from_double(110));
  p = pm.get(1);
  if (p.qty != hft::qty_from_double(1)) return 2;
  // realized ~ 10
  if (p.realized_pnl < 9.0) return 3;

  pm.mark_to_market(1, hft::price_from_double(120));
  p = pm.get(1);
  if (p.unrealized_pnl < 10.0) return 4;

  return 0;
}
