#pragma once

#include "hft/core/types.hpp"

#include <unordered_map>
#include <vector>

namespace hft {

class PositionManager {
public:
  void on_fill(const Fill& fill, Price mark_price = 0);

  void mark_to_market(SymbolId symbol, Price mark);

  [[nodiscard]] Position get(SymbolId symbol) const;
  [[nodiscard]] std::vector<Position> all() const;

  [[nodiscard]] double total_realized_pnl() const;
  [[nodiscard]] double total_unrealized_pnl() const;
  [[nodiscard]] double total_fees() const;
  [[nodiscard]] double equity() const {
    return total_realized_pnl() + total_unrealized_pnl() - total_fees();
  }

  [[nodiscard]] Qty net_qty(SymbolId symbol) const;
  [[nodiscard]] double exposure_usd(SymbolId symbol, Price mark) const;

  void reset();

private:
  std::unordered_map<SymbolId, Position> positions_;
};

}  // namespace hft
