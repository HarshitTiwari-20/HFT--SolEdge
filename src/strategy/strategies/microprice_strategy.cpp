#include "hft/strategy/strategies/microprice_strategy.hpp"

namespace hft {

MicropriceStrategy::MicropriceStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void MicropriceStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  divergence_bps_ = get("divergence_bps", 2.0);
  order_size_ = get("order_size", 0.2);
}

void MicropriceStrategy::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid() || feat.mid <= 0) return;
  const auto now = feat.last_update_ns ? feat.last_update_ns : now_ns_steady();
  if (now - last_signal_ns_ < cooldown_ns_) return;

  const double mid = price_to_double(feat.mid);
  const double micro = price_to_double(feat.micro);
  const double div_bps = 10'000.0 * (micro - mid) / mid;

  // Microprice above mid → buy pressure; below → sell
  if (div_bps >= divergence_bps_) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "micro_buy"));
    last_signal_ns_ = now;
  } else if (div_bps <= -divergence_bps_) {
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "micro_sell"));
    last_signal_ns_ = now;
  }
}

}  // namespace hft
