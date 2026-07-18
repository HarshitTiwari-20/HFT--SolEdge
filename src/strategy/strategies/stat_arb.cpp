#include "hft/strategy/strategies/stat_arb.hpp"

namespace hft {

StatArbFramework::StatArbFramework(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void StatArbFramework::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  z_entry_ = get("zscore_entry", 2.0);
  z_exit_ = get("zscore_exit", 0.5);
  order_size_ = get("order_size", 0.2);
  lookback_ = static_cast<std::size_t>(get("lookback", 500));
  vwap_ = indicators::VWAP(lookback_);
  spread_z_ = indicators::ZScore(std::min<std::size_t>(lookback_, 200));
}

double StatArbFramework::hedge_ratio(const std::vector<double>& y, const std::vector<double>& x) {
  if (y.size() != x.size() || y.size() < 2) return 1.0;
  const std::size_t n = y.size();
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  for (std::size_t i = 0; i < n; ++i) {
    sx += x[i];
    sy += y[i];
    sxx += x[i] * x[i];
    sxy += x[i] * y[i];
  }
  const double den = n * sxx - sx * sx;
  if (std::abs(den) < 1e-12) return 1.0;
  return (n * sxy - sx * sy) / den;
}

void StatArbFramework::on_trade(const TradeTick& trade, const MarketFeatures&,
                                std::vector<StrategySignal>&) {
  vwap_.update(price_to_double(trade.price), qty_to_double(trade.qty));
}

void StatArbFramework::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid() || feat.mid <= 0) return;
  const double y = price_to_double(feat.mid);
  const double x = vwap_.ready() ? vwap_.value() : y;

  y_hist_.push_back(y);
  x_hist_.push_back(x);
  if (y_hist_.size() > lookback_) {
    y_hist_.erase(y_hist_.begin());
    x_hist_.erase(x_hist_.begin());
  }
  if (y_hist_.size() >= 50) {
    beta_ = hedge_ratio(y_hist_, x_hist_);
  }

  // Spread = y - beta * x (cointegration residual proxy)
  const double spread = y - beta_ * x;
  spread_z_.update(spread);
  if (!spread_z_.ready()) return;
  last_z_ = spread_z_.z_last();

  if (position_dir_ == 0) {
    if (last_z_ >= z_entry_) {
      out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                               qty_from_double(order_size_), "sa_short"));
      position_dir_ = -1;
    } else if (last_z_ <= -z_entry_) {
      out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                               qty_from_double(order_size_), "sa_long"));
      position_dir_ = 1;
    }
  } else if (position_dir_ > 0 && last_z_ >= -z_exit_) {
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "sa_exit"));
    position_dir_ = 0;
  } else if (position_dir_ < 0 && last_z_ <= z_exit_) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "sa_exit"));
    position_dir_ = 0;
  }
}

}  // namespace hft
