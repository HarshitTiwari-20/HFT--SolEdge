#pragma once

#include "hft/core/event.hpp"
#include "hft/core/types.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace hft {

/// Full Level-2 order book with incremental updates and snapshot recovery.
/// Bids sorted descending, asks ascending (via map keys with custom order).
class OrderBook {
public:
  static constexpr std::size_t kMaxDepth = 1000;

  explicit OrderBook(SymbolId symbol = 0) : symbol_(symbol) {}

  void set_symbol(SymbolId s) noexcept { symbol_ = s; }
  [[nodiscard]] SymbolId symbol() const noexcept { return symbol_; }

  /// Apply full snapshot (clears existing book).
  void apply_snapshot(const BookSnapshotEvent& snap);

  /// Apply incremental delta. Returns false if sequence gap detected.
  [[nodiscard]] bool apply_delta(const BookDeltaEvent& delta);

  /// Force resync flag after gap.
  [[nodiscard]] bool needs_snapshot() const noexcept { return needs_snapshot_; }
  void clear_needs_snapshot() noexcept { needs_snapshot_ = false; }

  [[nodiscard]] SeqNum last_seq() const noexcept { return last_seq_; }

  // --- Top of book / metrics ---
  [[nodiscard]] std::optional<PriceLevel> best_bid() const;
  [[nodiscard]] std::optional<PriceLevel> best_ask() const;
  [[nodiscard]] Bbo bbo() const;

  [[nodiscard]] Price mid_price() const;
  [[nodiscard]] Price spread() const;
  [[nodiscard]] double spread_bps() const;

  /// Microprice = (ask * bid_qty + bid * ask_qty) / (bid_qty + ask_qty)
  [[nodiscard]] Price microprice() const;

  /// Weighted mid using top N levels by size.
  [[nodiscard]] Price weighted_mid(std::size_t levels = 5) const;

  /// Order book imbalance in [-1, 1]: (bid_vol - ask_vol) / (bid_vol + ask_vol)
  [[nodiscard]] double imbalance(std::size_t levels = 5) const;

  /// VWAP over top N levels on a side (or both if side ignored via optional).
  [[nodiscard]] Price vwap(Side side, std::size_t levels = 10) const;

  /// Volume within price distance (bps) of mid.
  [[nodiscard]] Qty bid_volume(std::size_t levels) const;
  [[nodiscard]] Qty ask_volume(std::size_t levels) const;

  /// Estimate queue position ahead for a resting order at price (same side).
  [[nodiscard]] Qty queue_ahead(Side side, Price price) const;

  [[nodiscard]] std::size_t bid_depth() const { return bids_.size(); }
  [[nodiscard]] std::size_t ask_depth() const { return asks_.size(); }

  /// Copy top N levels into out vectors (for strategies / UI).
  void top_bids(std::size_t n, std::vector<PriceLevel>& out) const;
  void top_asks(std::size_t n, std::vector<PriceLevel>& out) const;

  void clear();

private:
  void set_level(Side side, Price price, Qty qty, std::uint32_t order_count = 0);
  void delete_level(Side side, Price price);

  SymbolId symbol_{0};
  SeqNum last_seq_{0};
  bool needs_snapshot_{true};

  // price -> level (bids: higher price first via reverse iteration)
  std::map<Price, PriceLevel, std::greater<Price>> bids_;
  std::map<Price, PriceLevel, std::less<Price>> asks_;
};

}  // namespace hft
