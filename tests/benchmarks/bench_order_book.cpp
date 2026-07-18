#include "hft/market_data/order_book.hpp"

#include <chrono>
#include <cstdio>

int main() {
  hft::OrderBook book(1);
  hft::BookSnapshotEvent snap;
  snap.symbol = 1;
  snap.seq = 1;
  snap.bid_count = 20;
  snap.ask_count = 20;
  for (int i = 0; i < 20; ++i) {
    snap.bids[static_cast<std::size_t>(i)] = {hft::price_from_double(100.0 - i * 0.01),
                                              hft::qty_from_double(1 + i), 1};
    snap.asks[static_cast<std::size_t>(i)] = {hft::price_from_double(100.01 + i * 0.01),
                                              hft::qty_from_double(1 + i), 1};
  }
  book.apply_snapshot(snap);

  constexpr int N = 200000;
  const auto t0 = std::chrono::steady_clock::now();
  for (int i = 0; i < N; ++i) {
    hft::BookDeltaEvent d;
    d.symbol = 1;
    d.prev_seq = static_cast<hft::SeqNum>(i);
    d.first_seq = static_cast<hft::SeqNum>(i + 1);
    d.last_seq = static_cast<hft::SeqNum>(i + 1);
    d.bid_count = 1;
    d.ask_count = 1;
    d.levels[0] = {hft::price_from_double(100.0), hft::qty_from_double(1 + (i % 5)), hft::Side::Buy};
    d.levels[1] = {hft::price_from_double(100.01), hft::qty_from_double(1 + (i % 7)), hft::Side::Sell};
    // Reset book periodically so sequence stays valid
    if (i % 1000 == 0) {
      snap.seq = static_cast<hft::SeqNum>(i);
      book.apply_snapshot(snap);
      d.prev_seq = snap.seq;
    }
    (void)book.apply_delta(d);
    (void)book.imbalance(5);
    (void)book.microprice();
  }
  const auto t1 = std::chrono::steady_clock::now();
  const double us = std::chrono::duration<double, std::micro>(t1 - t0).count();
  std::printf("order_book updates: %.2f us/op  (%.0f ops/sec)\n", us / N, N / (us * 1e-6));
  return 0;
}
