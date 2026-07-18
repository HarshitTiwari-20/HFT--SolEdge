#include "hft/strategy/strategies/momentum_ignition.hpp"

namespace hft {

MomentumIgnitionStrategy::MomentumIgnitionStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void MomentumIgnitionStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  burst_volume_ = get("burst_volume", 50.0);
  window_ns_ = static_cast<std::int64_t>(get("window_ms", 500) * 1e6);
  order_size_ = get("order_size", 0.3);
  min_consecutive_ = static_cast<int>(get("min_consecutive", 3));
}

void MomentumIgnitionStrategy::on_market(const MarketFeatures&, std::vector<StrategySignal>&) {}

void MomentumIgnitionStrategy::on_trade(const TradeTick& trade, const MarketFeatures& feat,
                                        std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid()) return;
  const auto ts = trade.local_ts_ns ? trade.local_ts_ns : now_ns_steady();
  window_.push_back({ts, trade.aggressor, qty_to_double(trade.qty)});
  while (!window_.empty() && ts - window_.front().ts_ns > window_ns_) window_.pop_front();

  double buy_v = 0, sell_v = 0;
  int buy_streak = 0, sell_streak = 0, cur_buy = 0, cur_sell = 0;
  for (const auto& t : window_) {
    if (t.side == Side::Buy) {
      buy_v += t.qty;
      ++cur_buy;
      cur_sell = 0;
      buy_streak = std::max(buy_streak, cur_buy);
    } else {
      sell_v += t.qty;
      ++cur_sell;
      cur_buy = 0;
      sell_streak = std::max(sell_streak, cur_sell);
    }
  }

  // Large aggressive buyers + consecutive market buys
  if (buy_v >= burst_volume_ && buy_streak >= min_consecutive_) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "mom_buy"));
    window_.clear();
  } else if (sell_v >= burst_volume_ && sell_streak >= min_consecutive_) {
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "mom_sell"));
    window_.clear();
  }
}

}  // namespace hft
