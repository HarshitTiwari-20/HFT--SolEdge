#include "hft/risk/risk_engine.hpp"
#include "hft/core/logger.hpp"

#include <cmath>
#include <cstring>

namespace hft {

RiskEngine::RiskEngine(RiskConfig cfg) : cfg_(std::move(cfg)) {}

IRiskGate::Decision RiskEngine::check_order(const OrderRequest& req, const Position& pos,
                                            Price mid, double equity) {
  Decision d;
  d.allow = true;

  if (is_killed()) {
    d.allow = false;
    std::snprintf(d.reason, sizeof(d.reason), "kill switch: %s", kill_reason_);
    return d;
  }

  const auto now = now_ns_steady();
  if (circuit_open_) {
    if (now < circuit_until_ns_) {
      d.allow = false;
      std::snprintf(d.reason, sizeof(d.reason), "circuit breaker open");
      return d;
    }
    circuit_open_ = false;
  }

  // Daily loss
  if (day_pnl_ <= -std::abs(cfg_.daily_loss_limit)) {
    kill("daily loss limit breached");
    d.allow = false;
    std::snprintf(d.reason, sizeof(d.reason), "daily loss limit");
    return d;
  }

  // Max drawdown
  if (peak_equity_ > 0 && (peak_equity_ - equity) >= cfg_.max_drawdown) {
    kill("max drawdown breached");
    d.allow = false;
    std::snprintf(d.reason, sizeof(d.reason), "max drawdown");
    return d;
  }

  // Position / inventory limits after hypothetical fill.
  // Always allow risk-reducing orders (those that shrink |position|).
  const Qty signed_add = (req.side == Side::Buy) ? req.qty : -req.qty;
  const Qty new_qty = pos.qty + signed_add;
  const Qty abs_now = std::abs(pos.qty);
  const Qty abs_new = std::abs(new_qty);
  const bool reduces_risk = abs_new < abs_now;

  if (!reduces_risk && abs_new > cfg_.max_position) {
    d.allow = false;
    std::snprintf(d.reason, sizeof(d.reason), "max position exceeded");
    return d;
  }
  if (!reduces_risk && abs_new > cfg_.max_inventory) {
    d.allow = false;
    std::snprintf(d.reason, sizeof(d.reason), "max inventory exceeded");
    return d;
  }

  // Notional
  Price px = req.price > 0 ? req.price : mid;
  if (px > 0) {
    const double notional = std::abs(price_to_double(px) * qty_to_double(req.qty));
    if (notional > cfg_.max_order_notional) {
      d.allow = false;
      std::snprintf(d.reason, sizeof(d.reason), "max order notional");
      return d;
    }
    const double exposure =
        std::abs(price_to_double(px) * qty_to_double(new_qty));
    // Allow exposure over limit only when reducing absolute size
    if (!reduces_risk && exposure > cfg_.max_exposure_usd) {
      d.allow = false;
      std::snprintf(d.reason, sizeof(d.reason), "max exposure");
      return d;
    }
  }

  // Spread filter
  if (last_spread_bps_ > 0) {
    if (last_spread_bps_ < cfg_.min_spread_bps &&
        (req.type == OrderType::PostOnly || req.post_only)) {
      // OK to post in tight market
    }
    if (last_spread_bps_ > cfg_.max_spread_bps &&
        (req.type == OrderType::Market || req.type == OrderType::IOC)) {
      d.allow = false;
      std::snprintf(d.reason, sizeof(d.reason), "spread too wide for aggressive order");
      return d;
    }
  }

  // Volatility filter
  if (last_vol_ > cfg_.max_volatility &&
      (req.type == OrderType::Market || req.type == OrderType::IOC)) {
    d.allow = false;
    std::snprintf(d.reason, sizeof(d.reason), "volatility filter");
    return d;
  }

  // Slippage protection: limit buy not far above mid / sell not far below
  if (mid > 0 && req.price > 0 &&
      (req.type == OrderType::Limit || req.type == OrderType::IOC)) {
    const double mid_d = price_to_double(mid);
    const double px_d = price_to_double(req.price);
    const double slip_bps = 10'000.0 * (px_d - mid_d) / mid_d;
    if (req.side == Side::Buy && slip_bps > cfg_.max_slippage_bps) {
      d.allow = false;
      std::snprintf(d.reason, sizeof(d.reason), "slippage protection buy");
      return d;
    }
    if (req.side == Side::Sell && -slip_bps > cfg_.max_slippage_bps) {
      d.allow = false;
      std::snprintf(d.reason, sizeof(d.reason), "slippage protection sell");
      return d;
    }
  }

  return d;
}

void RiskEngine::kill(std::string_view reason) {
  killed_.store(true, std::memory_order_release);
  std::snprintf(kill_reason_, sizeof(kill_reason_), "%.*s",
                static_cast<int>(std::min(reason.size(), sizeof(kill_reason_) - 1)),
                reason.data());
  HFT_LOG_FATAL("Risk", "KILL SWITCH: %s", kill_reason_);
  if (bus_) {
    Event e = Event::make(EventType::KillSwitch);
    std::snprintf(e.payload.kill.reason, sizeof(e.payload.kill.reason), "%s", kill_reason_);
    e.payload.kill.ts_ns = now_ns_steady();
    (void)bus_->publish(e);
  }
  // Cancel-all should be triggered by app on KillSwitch event
}

void RiskEngine::reset_kill() {
  killed_.store(false, std::memory_order_release);
  kill_reason_[0] = '\0';
  HFT_LOG_WARN("Risk", "kill switch reset");
}

void RiskEngine::on_pnl_update(double realized_delta, double equity) {
  day_pnl_ += realized_delta;
  last_equity_ = equity;
  if (equity > peak_equity_) peak_equity_ = equity;
  if (peak_equity_ > 0 && (peak_equity_ - equity) >= cfg_.max_drawdown) {
    kill("max drawdown");
  }
  if (day_pnl_ <= -std::abs(cfg_.daily_loss_limit)) {
    kill("daily loss limit");
  }
}

void RiskEngine::on_reject() {
  const auto now = now_ns_steady();
  reject_times_ns_.push_back(now);
  const auto window = 60LL * 1'000'000'000LL;
  while (!reject_times_ns_.empty() && now - reject_times_ns_.front() > window) {
    reject_times_ns_.pop_front();
  }
  if (cfg_.kill_switch_on_reject_burst &&
      static_cast<int>(reject_times_ns_.size()) >= cfg_.max_rejects_per_minute) {
    maybe_trip_circuit("reject burst");
  }
}

void RiskEngine::on_market(double spread_bps, double realized_vol) {
  last_spread_bps_ = spread_bps;
  last_vol_ = realized_vol;
}

void RiskEngine::on_event(const Event& event) {
  if (event.type == EventType::OrderReject) {
    on_reject();
  } else if (event.type == EventType::KillSwitch) {
    killed_.store(true, std::memory_order_release);
  }
}

void RiskEngine::maybe_trip_circuit(std::string_view reason) {
  circuit_open_ = true;
  circuit_until_ns_ =
      now_ns_steady() + static_cast<std::int64_t>(cfg_.circuit_breaker_cooldown_sec) * 1'000'000'000LL;
  HFT_LOG_ERROR("Risk", "circuit breaker: %.*s cooldown=%ds",
                static_cast<int>(reason.size()), reason.data(),
                cfg_.circuit_breaker_cooldown_sec);
  publish_alert(RiskAlertEvent::Level::Critical, reason);
}

void RiskEngine::publish_alert(RiskAlertEvent::Level level, std::string_view msg) {
  if (!bus_) return;
  Event e = Event::make(EventType::RiskAlert);
  e.payload.risk_alert.level = level;
  std::snprintf(e.payload.risk_alert.message, sizeof(e.payload.risk_alert.message),
                "%.*s", static_cast<int>(std::min(msg.size(), sizeof(e.payload.risk_alert.message) - 1)),
                msg.data());
  e.payload.risk_alert.ts_ns = now_ns_steady();
  (void)bus_->publish(e);
}

}  // namespace hft
