#include "hft/strategy/strategies/order_book_imbalance.hpp"

namespace hft {

OrderBookImbalanceStrategy::OrderBookImbalanceStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void OrderBookImbalanceStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  threshold_ = get("imbalance_threshold", 0.3);
  order_size_ = get("order_size", 0.2);
  levels_ = static_cast<std::size_t>(get("levels", 5));
  cooldown_ms_ = get("cooldown_ms", 100);
}

void OrderBookImbalanceStrategy::on_market(const MarketFeatures& feat,
                                           std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid()) return;
  const auto now = feat.last_update_ns ? feat.last_update_ns : now_ns_steady();
  if (now - last_signal_ns_ < static_cast<std::int64_t>(cooldown_ms_ * 1e6)) return;

  // Prefer book-computed imbalance if available via md
  double imb = feat.imbalance;
  if (ctx_.md) {
    if (auto* bk = const_cast<MarketDataEngine*>(ctx_.md)->book(symbol_)) {
      imb = bk->imbalance(levels_);
    }
  }

  // Respect inventory if position manager is available
  double inv = 0.0;
  if (ctx_.positions) {
    inv = qty_to_double(ctx_.positions->get(symbol_).qty);
  }
  const double max_inv = order_size_ * 20.0;  // soft cap relative to size

  // Strong bid pressure → buy (short-term lift); strong ask → sell
  if (imb >= threshold_ && inv < max_inv) {
    auto sig = make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                          qty_from_double(order_size_), "obi_buy");
    out.push_back(sig);
    last_signal_ns_ = now;
  } else if (imb <= -threshold_ && inv > -max_inv) {
    auto sig = make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                          qty_from_double(order_size_), "obi_sell");
    out.push_back(sig);
    last_signal_ns_ = now;
  }
}

}  // namespace hft
