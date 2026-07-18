#include "hft/strategy/strategies/mean_reversion.hpp"

namespace hft {

MeanReversionStrategy::MeanReversionStrategy(StrategyId id, SymbolId symbol)
    : id_(id), symbol_(symbol) {}

void MeanReversionStrategy::configure(const std::map<std::string, double>& params) {
  auto get = [&](const char* k, double def) {
    auto it = params.find(k);
    return it == params.end() ? def : it->second;
  };
  z_entry_ = get("zscore_entry", 2.0);
  z_exit_ = get("zscore_exit", 0.5);
  order_size_ = get("order_size", 0.25);
  const auto w = static_cast<std::size_t>(get("vwap_window", 200));
  vwap_ = indicators::VWAP(w);
  zscore_ = indicators::ZScore(w);
}

void MeanReversionStrategy::on_trade(const TradeTick& trade, const MarketFeatures&,
                                     std::vector<StrategySignal>&) {
  vwap_.update(price_to_double(trade.price), qty_to_double(trade.qty));
}

void MeanReversionStrategy::on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) {
  if (!feat.bbo.valid() || feat.mid <= 0) return;
  const double mid = price_to_double(feat.mid);
  const double anchor = vwap_.ready() ? vwap_.value() : (feat.vwap > 0 ? feat.vwap : mid);
  const double residual = mid - anchor;
  zscore_.update(residual);
  if (!zscore_.ready()) return;

  const double z = zscore_.z_last();

  if (position_dir_ == 0) {
    if (z >= z_entry_) {
      // Price extended above VWAP → short (reversion)
      out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                               qty_from_double(order_size_), "mr_short"));
      position_dir_ = -1;
    } else if (z <= -z_entry_) {
      out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                               qty_from_double(order_size_), "mr_long"));
      position_dir_ = 1;
    }
  } else if (position_dir_ > 0 && z >= -z_exit_) {
    out.push_back(make_place(Side::Sell, OrderType::IOC, feat.bbo.bid,
                             qty_from_double(order_size_), "mr_exit"));
    position_dir_ = 0;
  } else if (position_dir_ < 0 && z <= z_exit_) {
    out.push_back(make_place(Side::Buy, OrderType::IOC, feat.bbo.ask,
                             qty_from_double(order_size_), "mr_exit"));
    position_dir_ = 0;
  }
}

}  // namespace hft
