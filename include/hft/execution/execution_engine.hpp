#pragma once

#include "hft/core/event_engine.hpp"
#include "hft/core/types.hpp"
#include "hft/execution/order_manager.hpp"
#include "hft/execution/position_manager.hpp"

#include <memory>

namespace hft {

class IRiskGate;  // forward

/// Orchestrates order path: strategy signal → risk → order manager → exchange.
class ExecutionEngine : public IEventHandler {
public:
  ExecutionEngine(OrderManager& om, PositionManager& pm, EventEngine* bus = nullptr);

  void set_risk_gate(IRiskGate* risk) { risk_ = risk; }
  void set_event_engine(EventEngine* bus) { bus_ = bus; }

  /// Process strategy signal (place/cancel/replace).
  bool handle_signal(const StrategySignal& signal);

  void on_event(const Event& event) override;

  OrderManager& orders() { return om_; }
  PositionManager& positions() { return pm_; }

  [[nodiscard]] std::uint64_t signals_accepted() const { return accepted_; }
  [[nodiscard]] std::uint64_t signals_rejected() const { return rejected_; }

private:
  OrderManager& om_;
  PositionManager& pm_;
  EventEngine* bus_{nullptr};
  IRiskGate* risk_{nullptr};
  std::uint64_t accepted_{0};
  std::uint64_t rejected_{0};
};

/// Minimal risk gate interface to avoid circular includes.
class IRiskGate {
public:
  virtual ~IRiskGate() = default;
  struct Decision {
    bool allow{true};
    char reason[128]{};
  };
  virtual Decision check_order(const OrderRequest& req, const Position& pos,
                               Price mid, double equity) = 0;
  virtual bool is_killed() const = 0;
};

}  // namespace hft
