#pragma once

#include "hft/core/event.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/strategy/strategy.hpp"

#include <vector>

namespace hft {

class StrategyEngine : public IEventHandler {
public:
  StrategyEngine() = default;

  void set_event_engine(EventEngine* bus) { bus_ = bus; }
  void set_context_sources(const MarketDataEngine* md, const PositionManager* pm,
                           const OrderManager* om) {
    md_ = md;
    pm_ = pm;
    om_ = om;
  }

  void add_strategy(StrategyPtr strategy);
  void start();
  void stop();

  void on_event(const Event& event) override;

  /// Manual drive for backtest (deterministic).
  void on_features(const MarketFeatures& feat);
  void on_trade_tick(const TradeTick& trade);
  void tick_timer(std::int64_t now_ns);

  [[nodiscard]] const std::vector<StrategyPtr>& strategies() const { return strategies_; }

private:
  void publish_signals(std::vector<StrategySignal>& signals);
  StrategyContext make_ctx(const IStrategy& s) const;

  EventEngine* bus_{nullptr};
  const MarketDataEngine* md_{nullptr};
  const PositionManager* pm_{nullptr};
  const OrderManager* om_{nullptr};
  std::vector<StrategyPtr> strategies_;
};

}  // namespace hft
