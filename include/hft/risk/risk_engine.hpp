#pragma once

#include "hft/core/config.hpp"
#include "hft/core/event.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/core/types.hpp"
#include "hft/execution/execution_engine.hpp"
#include "hft/execution/position_manager.hpp"

#include <atomic>
#include <deque>
#include <string>

namespace hft {

class RiskEngine : public IRiskGate, public IEventHandler {
public:
  explicit RiskEngine(RiskConfig cfg = {});

  void set_config(const RiskConfig& cfg) { cfg_ = cfg; }
  [[nodiscard]] const RiskConfig& config() const { return cfg_; }

  void set_event_engine(EventEngine* bus) { bus_ = bus; }
  void set_position_manager(PositionManager* pm) { pm_ = pm; }

  Decision check_order(const OrderRequest& req, const Position& pos,
                       Price mid, double equity) override;

  [[nodiscard]] bool is_killed() const override {
    return killed_.load(std::memory_order_acquire);
  }

  void kill(std::string_view reason);
  void reset_kill();

  /// Update daily PnL tracking (call on fills / MTM).
  void on_pnl_update(double realized_delta, double equity);
  void on_reject();
  void on_market(double spread_bps, double realized_vol);

  void on_event(const Event& event) override;

  [[nodiscard]] double day_pnl() const { return day_pnl_; }
  [[nodiscard]] double peak_equity() const { return peak_equity_; }
  [[nodiscard]] double drawdown() const {
    return peak_equity_ - last_equity_;
  }
  [[nodiscard]] bool circuit_open() const { return circuit_open_; }

private:
  void maybe_trip_circuit(std::string_view reason);
  void publish_alert(RiskAlertEvent::Level level, std::string_view msg);

  RiskConfig cfg_;
  EventEngine* bus_{nullptr};
  PositionManager* pm_{nullptr};

  std::atomic<bool> killed_{false};
  bool circuit_open_{false};
  std::int64_t circuit_until_ns_{0};

  double day_pnl_{0};
  double peak_equity_{0};
  double last_equity_{0};
  double last_spread_bps_{0};
  double last_vol_{0};

  std::deque<std::int64_t> reject_times_ns_;
  char kill_reason_[128]{};
};

}  // namespace hft
