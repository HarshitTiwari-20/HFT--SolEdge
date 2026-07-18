#include "hft/strategy/strategies/trend_following.hpp"

namespace hft {

TrendFollowingStrategy::TrendFollowingStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void TrendFollowingStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  order_size_ = get("order_size", 0.25);
  adx_min_ = get("adx_min", 20.0);
  ema_fast_ = indicators::EMA(static_cast<std::size_t>(get("ema_fast", 20)));
  ema_slow_ = indicators::EMA(static_cast<std::size_t>(get("ema_slow", 50)));
}

void TrendFollowingStrategy::on_trade(const TradeTick& trade, const MarketFeatures&,
                                      std::vector<StrategySignal>&) {
  const double px = price_to_double(trade.price);
  last_close_ = px;
  last_high_ = std::max(last_high_ > 0 ? last_high_ : px, px);
  last_low_ = (last_low_ > 0) ? std::min(last_low_, px) : px;
  ema_fast_.update(px);
  ema_slow_.update(px);
  if (last_high_ > 0 && last_low_ > 0) {
    adx_.update(last_high_, last_low_, last_close_);
    // reset bar extremes loosely for tick stream
    last_high_ = px;
    last_low_ = px;
  }
}

void TrendFollowingStrategy::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid()) return;
  if (!ema_fast_.ready() || !ema_slow_.ready()) return;

  // Regime filter: require trending market
  if (adx_.ready() && adx_.value() < adx_min_) return;

  const double fast = ema_fast_.value();
  const double slow = ema_slow_.value();
  // Order flow bias from features
  const bool flow_up = feat.cvd > 0 || feat.ofi_delta > 0;
  const bool flow_dn = feat.cvd < 0 || feat.ofi_delta < 0;

  if (position_dir_ <= 0 && fast > slow && flow_up) {
    if (position_dir_ < 0) {
      out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                               qty_from_double(order_size_), "trend_cover"));
    }
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "trend_long"));
    position_dir_ = 1;
  } else if (position_dir_ >= 0 && fast < slow && flow_dn) {
    if (position_dir_ > 0) {
      out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                               qty_from_double(order_size_), "trend_flat"));
    }
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "trend_short"));
    position_dir_ = -1;
  }
}

}  // namespace hft
