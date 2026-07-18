#pragma once

#include "hft/core/types.hpp"
#include "hft/market_data/market_data_engine.hpp"
#include "hft/execution/position_manager.hpp"
#include "hft/execution/order_manager.hpp"

#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace hft {

struct StrategyContext {
  const MarketDataEngine* md{nullptr};
  const PositionManager* positions{nullptr};
  const OrderManager* orders{nullptr};
  StrategyId id{0};
  SymbolId symbol{0};
};

/// Plugin interface for all strategies.
class IStrategy {
public:
  virtual ~IStrategy() = default;

  [[nodiscard]] virtual std::string_view name() const = 0;
  [[nodiscard]] virtual StrategyId id() const = 0;
  [[nodiscard]] virtual SymbolId symbol() const = 0;
  [[nodiscard]] virtual bool enabled() const { return enabled_; }

  virtual void set_enabled(bool e) { enabled_ = e; }
  virtual void configure(const std::map<std::string, double>& params) = 0;
  virtual void on_start(const StrategyContext& ctx) { ctx_ = ctx; }
  virtual void on_stop() {}

  /// Called on BBO / book updates.
  virtual void on_market(const MarketFeatures& feat, std::vector<StrategySignal>& out) = 0;

  /// Called on trades.
  virtual void on_trade(const TradeTick& trade, const MarketFeatures& feat,
                        std::vector<StrategySignal>& out) {
    (void)trade;
    (void)feat;
    (void)out;
  }

  /// Called on fills for this strategy's orders.
  virtual void on_fill(const Fill& fill) { (void)fill; }

  /// Periodic timer (e.g. quote refresh).
  virtual void on_timer(std::int64_t now_ns, std::vector<StrategySignal>& out) {
    (void)now_ns;
    (void)out;
  }

protected:
  StrategyContext ctx_{};
  bool enabled_{true};

  StrategySignal make_place(Side side, OrderType type, Price price, Qty qty,
                            const char* tag = "") const {
    StrategySignal s;
    s.strategy_id = id();
    s.symbol = symbol();
    s.action = SignalAction::Place;
    s.order.side = side;
    s.order.type = type;
    s.order.price = price;
    s.order.qty = qty;
    s.order.symbol = symbol();
    s.order.strategy_id = id();
    s.ts_ns = now_ns_steady();
    if (tag) {
      std::snprintf(s.tag, sizeof(s.tag), "%s", tag);
    }
    return s;
  }

  StrategySignal make_cancel(OrderId oid) const {
    StrategySignal s;
    s.strategy_id = id();
    s.symbol = symbol();
    s.action = SignalAction::Cancel;
    s.target_order_id = oid;
    s.ts_ns = now_ns_steady();
    return s;
  }
};

using StrategyPtr = std::unique_ptr<IStrategy>;

/// Factory registration.
class StrategyFactory {
public:
  using Creator = std::function<StrategyPtr(StrategyId id, SymbolId symbol)>;

  static StrategyFactory& instance();
  void register_type(std::string name, Creator creator);
  [[nodiscard]] StrategyPtr create(const std::string& name, StrategyId id, SymbolId symbol) const;

private:
  std::map<std::string, Creator> creators_;
};

#define HFT_REGISTER_STRATEGY(Name, Type)                                                         \
  namespace {                                                                                      \
  const bool _reg_##Type = [] {                                                                   \
    ::hft::StrategyFactory::instance().register_type(                                             \
        Name, [](::hft::StrategyId id, ::hft::SymbolId sym) -> ::hft::StrategyPtr {               \
          return std::make_unique<Type>(id, sym);                                                 \
        });                                                                                       \
    return true;                                                                                  \
  }();                                                                                            \
  }

}  // namespace hft
