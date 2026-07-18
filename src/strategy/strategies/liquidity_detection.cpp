#include "hft/strategy/strategies/liquidity_detection.hpp"

namespace hft {

LiquidityDetectionStrategy::LiquidityDetectionStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void LiquidityDetectionStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  wall_multiplier_ = get("wall_multiplier", 5.0);
  order_size_ = get("order_size", 0.2);
}

void LiquidityDetectionStrategy::on_market(const MarketFeatures& feat,
                                           std::vector<StrategySignal>& out) {
  if (!ctx_.md || !feat.bbo.valid()) return;
  auto* bk = const_cast<MarketDataEngine*>(ctx_.md)->book(symbol_);
  if (!bk) return;

  std::vector<PriceLevel> bids, asks;
  bk->top_bids(10, bids);
  bk->top_asks(10, asks);
  if (bids.empty() || asks.empty()) return;

  double avg_bid = 0, avg_ask = 0;
  for (const auto& l : bids) avg_bid += qty_to_double(l.qty);
  for (const auto& l : asks) avg_ask += qty_to_double(l.qty);
  avg_bid /= static_cast<double>(bids.size());
  avg_ask /= static_cast<double>(asks.size());

  // Detect walls
  wall_bid_ = 0;
  wall_ask_ = 0;
  for (const auto& l : bids) {
    if (qty_to_double(l.qty) >= wall_multiplier_ * avg_bid) {
      wall_bid_ = l.price;
      wall_bid_qty_ = l.qty;
      break;
    }
  }
  for (const auto& l : asks) {
    if (qty_to_double(l.qty) >= wall_multiplier_ * avg_ask) {
      wall_ask_ = l.price;
      wall_ask_qty_ = l.qty;
      break;
    }
  }

  // Fake wall: wall disappears without enough trade absorption → fade
  // Absorption: large trades at wall without price through → join
  if (absorbed_at_bid_ > qty_to_double(wall_bid_qty_) * 0.5 && wall_bid_ > 0) {
    // Absorption at bid wall → bullish
    out.push_back(make_place(Side::Buy, OrderType::Limit, wall_bid_,
                             qty_from_double(order_size_), "abs_bid"));
    absorbed_at_bid_ = 0;
  }
  if (absorbed_at_ask_ > qty_to_double(wall_ask_qty_) * 0.5 && wall_ask_ > 0) {
    out.push_back(make_place(Side::Sell, OrderType::Limit, wall_ask_,
                             qty_from_double(order_size_), "abs_ask"));
    absorbed_at_ask_ = 0;
  }
}

void LiquidityDetectionStrategy::on_trade(const TradeTick& trade, const MarketFeatures&,
                                          std::vector<StrategySignal>&) {
  const double q = qty_to_double(trade.qty);
  if (wall_bid_ > 0 && trade.price <= wall_bid_ && trade.aggressor == Side::Sell) {
    absorbed_at_bid_ += q;
  }
  if (wall_ask_ > 0 && trade.price >= wall_ask_ && trade.aggressor == Side::Buy) {
    absorbed_at_ask_ += q;
  }
}

}  // namespace hft
