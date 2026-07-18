#include "hft/strategy/strategies/order_flow.hpp"

namespace hft {

OrderFlowStrategy::OrderFlowStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void OrderFlowStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  delta_threshold_ = get("delta_threshold", 20.0);
  order_size_ = get("order_size", 0.2);
  window_ns_ = static_cast<std::int64_t>(get("window_ms", 1000) * 1e6);
}

void OrderFlowStrategy::on_trade(const TradeTick& trade, const MarketFeatures& feat,
                                 std::vector<StrategySignal>& out) {
  const auto ts = trade.local_ts_ns ? trade.local_ts_ns : now_ns_steady();
  if (window_start_ == 0) window_start_ = ts;
  if (ts - window_start_ > window_ns_) {
    flow_.reset_delta();
    window_start_ = ts;
  }
  flow_.on_trade(trade.aggressor, qty_to_double(trade.qty));

  if (!feat.bbo.valid()) return;
  if (ts - last_signal_ns_ < 100'000'000) return;

  const double d = flow_.delta();
  if (d >= delta_threshold_) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "of_buy"));
    last_signal_ns_ = ts;
    flow_.reset_delta();
  } else if (d <= -delta_threshold_) {
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "of_sell"));
    last_signal_ns_ = ts;
    flow_.reset_delta();
  }
}

void OrderFlowStrategy::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  // Also react to cumulative CVD extremes from features
  if (!feat.bbo.valid()) return;
  (void)out;
}

}  // namespace hft
