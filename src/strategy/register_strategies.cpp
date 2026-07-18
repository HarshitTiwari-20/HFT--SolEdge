#include "hft/strategy/strategies/market_making.hpp"
#include "hft/strategy/strategies/order_book_imbalance.hpp"
#include "hft/strategy/strategies/microprice_strategy.hpp"
#include "hft/strategy/strategies/momentum_ignition.hpp"
#include "hft/strategy/strategies/mean_reversion.hpp"
#include "hft/strategy/strategies/trend_following.hpp"
#include "hft/strategy/strategies/liquidity_detection.hpp"
#include "hft/strategy/strategies/stat_arb.hpp"
#include "hft/strategy/strategies/volume_profile.hpp"
#include "hft/strategy/strategies/order_flow.hpp"

namespace hft {

void register_all_strategies() {
  auto& f = StrategyFactory::instance();
  f.register_type("market_making", [](StrategyId id, SymbolId s) {
    return std::make_unique<MarketMakingStrategy>(id, s);
  });
  f.register_type("order_book_imbalance", [](StrategyId id, SymbolId s) {
    return std::make_unique<OrderBookImbalanceStrategy>(id, s);
  });
  f.register_type("microprice", [](StrategyId id, SymbolId s) {
    return std::make_unique<MicropriceStrategy>(id, s);
  });
  f.register_type("momentum_ignition", [](StrategyId id, SymbolId s) {
    return std::make_unique<MomentumIgnitionStrategy>(id, s);
  });
  f.register_type("mean_reversion", [](StrategyId id, SymbolId s) {
    return std::make_unique<MeanReversionStrategy>(id, s);
  });
  f.register_type("trend_following", [](StrategyId id, SymbolId s) {
    return std::make_unique<TrendFollowingStrategy>(id, s);
  });
  f.register_type("liquidity_detection", [](StrategyId id, SymbolId s) {
    return std::make_unique<LiquidityDetectionStrategy>(id, s);
  });
  f.register_type("stat_arb", [](StrategyId id, SymbolId s) {
    return std::make_unique<StatArbFramework>(id, s);
  });
  f.register_type("volume_profile", [](StrategyId id, SymbolId s) {
    return std::make_unique<VolumeProfileStrategy>(id, s);
  });
  f.register_type("order_flow", [](StrategyId id, SymbolId s) {
    return std::make_unique<OrderFlowStrategy>(id, s);
  });
}

}  // namespace hft
