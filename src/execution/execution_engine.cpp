#include "hft/execution/execution_engine.hpp"
#include "hft/core/logger.hpp"

namespace hft {

ExecutionEngine::ExecutionEngine(OrderManager& om, PositionManager& pm, EventEngine* bus)
    : om_(om), pm_(pm), bus_(bus) {}

bool ExecutionEngine::handle_signal(const StrategySignal& signal) {
  if (risk_ && risk_->is_killed()) {
    ++rejected_;
    HFT_LOG_WARN("Execution", "signal blocked: kill switch active");
    return false;
  }

  switch (signal.action) {
    case SignalAction::None:
      return true;

    case SignalAction::Cancel:
      ++accepted_;
      return om_.cancel(signal.target_order_id);

    case SignalAction::CancelAll:
      ++accepted_;
      om_.cancel_all(signal.symbol);
      return true;

    case SignalAction::CancelReplace: {
      auto req = signal.order;
      req.strategy_id = signal.strategy_id;
      req.symbol = signal.symbol;
      if (risk_) {
        auto pos = pm_.get(signal.symbol);
        auto d = risk_->check_order(req, pos, 0, pm_.equity());
        if (!d.allow) {
          ++rejected_;
          HFT_LOG_WARN("Execution", "replace rejected by risk: %s", d.reason);
          return false;
        }
      }
      ++accepted_;
      return om_.cancel_replace(signal.target_order_id, req) != 0;
    }

    case SignalAction::Place: {
      auto req = signal.order;
      req.strategy_id = signal.strategy_id;
      req.symbol = signal.symbol;
      if (req.created_ts_ns == 0) req.created_ts_ns = signal.ts_ns ? signal.ts_ns : now_ns_steady();

      if (risk_) {
        auto pos = pm_.get(signal.symbol);
        auto d = risk_->check_order(req, pos, 0, pm_.equity());
        if (!d.allow) {
          ++rejected_;
          HFT_LOG_WARN("Execution", "order rejected by risk: %s", d.reason);
          if (bus_) {
            Event e = Event::make(EventType::RiskAlert);
            e.payload.risk_alert.level = RiskAlertEvent::Level::Warning;
            std::snprintf(e.payload.risk_alert.message, sizeof(e.payload.risk_alert.message),
                          "%s", d.reason);
            e.payload.risk_alert.ts_ns = now_ns_steady();
            (void)bus_->publish(e);
          }
          return false;
        }
      }
      const auto id = om_.place(req);
      if (id == 0) {
        ++rejected_;
        return false;
      }
      ++accepted_;
      return true;
    }
  }
  return false;
}

void ExecutionEngine::on_event(const Event& event) {
  switch (event.type) {
    case EventType::StrategySignal:
      handle_signal(event.payload.strategy_signal.signal);
      break;
    case EventType::OrderFill:
      // Position is updated synchronously in OrderManager::on_fill when the
      // exchange/sim reports the fill. Strategies still receive this event.
      break;
    default:
      break;
  }
}

}  // namespace hft
