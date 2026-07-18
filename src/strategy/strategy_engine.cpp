#include "hft/strategy/strategy_engine.hpp"
#include "hft/core/logger.hpp"

#include <functional>
#include <map>

namespace hft {

StrategyFactory& StrategyFactory::instance() {
  static StrategyFactory f;
  return f;
}

void StrategyFactory::register_type(std::string name, Creator creator) {
  creators_[std::move(name)] = std::move(creator);
}

StrategyPtr StrategyFactory::create(const std::string& name, StrategyId id, SymbolId symbol) const {
  auto it = creators_.find(name);
  if (it == creators_.end()) return nullptr;
  return it->second(id, symbol);
}

void StrategyEngine::add_strategy(StrategyPtr strategy) {
  if (!strategy) return;
  strategies_.push_back(std::move(strategy));
}

void StrategyEngine::start() {
  for (auto& s : strategies_) {
    s->on_start(make_ctx(*s));
    HFT_LOG_INFO("StrategyEngine", "started %.*s id=%u enabled=%d",
                 static_cast<int>(s->name().size()), s->name().data(),
                 static_cast<unsigned>(s->id()), s->enabled() ? 1 : 0);
  }
}

void StrategyEngine::stop() {
  for (auto& s : strategies_) s->on_stop();
}

StrategyContext StrategyEngine::make_ctx(const IStrategy& s) const {
  StrategyContext ctx;
  ctx.md = md_;
  ctx.positions = pm_;
  ctx.orders = om_;
  ctx.id = s.id();
  ctx.symbol = s.symbol();
  return ctx;
}

void StrategyEngine::publish_signals(std::vector<StrategySignal>& signals) {
  if (!bus_) return;
  for (auto& sig : signals) {
    Event e = Event::make(EventType::StrategySignal);
    e.payload.strategy_signal.signal = sig;
    (void)bus_->publish(std::move(e));
  }
}

void StrategyEngine::on_features(const MarketFeatures& feat) {
  std::vector<StrategySignal> out;
  out.reserve(8);
  for (auto& s : strategies_) {
    if (!s->enabled() || s->symbol() != feat.symbol) continue;
    s->on_market(feat, out);
  }
  publish_signals(out);
}

void StrategyEngine::on_trade_tick(const TradeTick& trade) {
  if (!md_) return;
  const auto* f = md_->features(trade.symbol);
  if (!f) return;
  std::vector<StrategySignal> out;
  for (auto& s : strategies_) {
    if (!s->enabled() || s->symbol() != trade.symbol) continue;
    s->on_trade(trade, *f, out);
  }
  publish_signals(out);
}

void StrategyEngine::tick_timer(std::int64_t now_ns) {
  std::vector<StrategySignal> out;
  for (auto& s : strategies_) {
    if (!s->enabled()) continue;
    s->on_timer(now_ns, out);
  }
  publish_signals(out);
}

void StrategyEngine::on_event(const Event& event) {
  switch (event.type) {
    case EventType::BboUpdate: {
      if (!md_) break;
      const auto& bbo = event.payload.bbo.bbo;
      if (const auto* f = md_->features(bbo.symbol)) on_features(*f);
      break;
    }
    case EventType::Trade:
      on_trade_tick(event.payload.trade.tick);
      break;
    case EventType::OrderFill: {
      const auto& fill = event.payload.order_fill.fill;
      for (auto& s : strategies_) {
        if (s->id() == fill.strategy_id) s->on_fill(fill);
      }
      break;
    }
    case EventType::Timer:
      tick_timer(event.payload.timer.fire_ns);
      break;
    default:
      break;
  }
}

}  // namespace hft
