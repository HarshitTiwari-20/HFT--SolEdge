#include "hft/market_data/order_book.hpp"
#include <cmath>

int test_order_book() {
  hft::OrderBook book(1);
  hft::BookSnapshotEvent snap;
  snap.symbol = 1;
  snap.seq = 10;
  snap.bid_count = 2;
  snap.ask_count = 2;
  snap.bids[0] = {hft::price_from_double(100.0), hft::qty_from_double(5), 1};
  snap.bids[1] = {hft::price_from_double(99.9), hft::qty_from_double(3), 1};
  snap.asks[0] = {hft::price_from_double(100.1), hft::qty_from_double(4), 1};
  snap.asks[1] = {hft::price_from_double(100.2), hft::qty_from_double(6), 1};
  book.apply_snapshot(snap);

  auto bbo = book.bbo();
  if (!bbo.valid()) return 1;
  if (std::abs(hft::price_to_double(bbo.bid) - 100.0) > 1e-9) return 2;
  if (std::abs(hft::price_to_double(bbo.ask) - 100.1) > 1e-9) return 3;

  const double imb = book.imbalance(2);
  if (imb < -1.0 || imb > 1.0) return 4;

  const auto micro = book.microprice();
  if (micro <= 0) return 5;

  // Delta delete bid level
  hft::BookDeltaEvent d;
  d.symbol = 1;
  d.prev_seq = 10;
  d.first_seq = 11;
  d.last_seq = 11;
  d.bid_count = 1;
  d.ask_count = 0;
  d.levels[0] = {hft::price_from_double(100.0), 0, hft::Side::Buy};
  if (!book.apply_delta(d)) return 6;
  if (std::abs(hft::price_to_double(book.bbo().bid) - 99.9) > 1e-9) return 7;

  // Gap detection
  hft::BookDeltaEvent gap;
  gap.symbol = 1;
  gap.prev_seq = 100;
  gap.first_seq = 200;
  gap.last_seq = 200;
  if (book.apply_delta(gap)) return 8;
  if (!book.needs_snapshot()) return 9;

  return 0;
}
