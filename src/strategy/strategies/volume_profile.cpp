#include "hft/strategy/strategies/volume_profile.hpp"

#include <algorithm>
#include <cmath>

namespace hft {

VolumeProfileStrategy::VolumeProfileStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {
  hist_.assign(static_cast<std::size_t>(bins_), 0.0);
}

void VolumeProfileStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  bins_ = static_cast<int>(get("bins", 50));
  order_size_ = get("order_size", 0.2);
  hist_.assign(static_cast<std::size_t>(std::max(bins_, 1)), 0.0);
}

void VolumeProfileStrategy::rebuild_profile() {
  if (hist_.empty()) return;
  auto max_it = std::max_element(hist_.begin(), hist_.end());
  auto min_it = std::min_element(hist_.begin(), hist_.end());
  const auto max_i = static_cast<std::size_t>(std::distance(hist_.begin(), max_it));
  const auto min_i = static_cast<std::size_t>(std::distance(hist_.begin(), min_it));
  if (price_max_ <= price_min_) return;
  const double step = (price_max_ - price_min_) / static_cast<double>(hist_.size());
  poc_ = price_min_ + (static_cast<double>(max_i) + 0.5) * step;
  hvn_ = poc_;
  lvn_ = price_min_ + (static_cast<double>(min_i) + 0.5) * step;
}

void VolumeProfileStrategy::on_trade(const TradeTick& trade, const MarketFeatures&,
                                     std::vector<StrategySignal>&) {
  const double px = price_to_double(trade.price);
  const double q = qty_to_double(trade.qty);
  if (price_min_ == 0 || px < price_min_) price_min_ = px * 0.995;
  if (price_max_ == 0 || px > price_max_) price_max_ = px * 1.005;
  if (price_max_ <= price_min_ || hist_.empty()) return;
  const double step = (price_max_ - price_min_) / static_cast<double>(hist_.size());
  auto idx = static_cast<std::size_t>((px - price_min_) / step);
  if (idx >= hist_.size()) idx = hist_.size() - 1;
  hist_[idx] += q;
  rebuild_profile();
}

void VolumeProfileStrategy::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid() || poc_ <= 0) return;
  const auto now = feat.last_update_ns ? feat.last_update_ns : now_ns_steady();
  if (now - last_signal_ns_ < 200'000'000) return;

  const double mid = price_to_double(feat.mid);
  // Fade extremes toward POC (mean reversion to high-volume node)
  const double dist_bps = 10'000.0 * (mid - poc_) / poc_;
  if (dist_bps > 15.0) {
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "vp_to_poc"));
    last_signal_ns_ = now;
  } else if (dist_bps < -15.0) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "vp_to_poc"));
    last_signal_ns_ = now;
  }
  // LVN breakout continuation
  if (lvn_ > 0 && std::abs(mid - lvn_) / lvn_ < 0.001 && feat.imbalance > 0.4) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "vp_lvn_brk"));
    last_signal_ns_ = now;
  }
}

}  // namespace hft
