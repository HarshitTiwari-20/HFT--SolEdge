#pragma once

#include "hft/core/event.hpp"
#include "hft/core/event_engine.hpp"
#include "hft/core/types.hpp"
#include "hft/execution/position_manager.hpp"
#include "hft/memory/object_pool.hpp"

#include <atomic>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

namespace hft {

/// Callback to send orders to exchange / simulator.
using OrderSubmitFn = std::function<bool(const OrderRequest&)>;
using OrderCancelFn = std::function<bool(OrderId client_order_id, OrderId exchange_order_id)>;
using OrderReplaceFn = std::function<bool(OrderId client_order_id, const OrderRequest& new_req)>;

/// Tracks live orders, cancel/replace state machine, client id generation.
class OrderManager : public IEventHandler {
public:
  explicit OrderManager(std::size_t pool_size = 4096);

  void set_event_engine(EventEngine* bus) { bus_ = bus; }
  /// Update positions immediately on fill (required so risk sees current inventory).
  void set_position_manager(PositionManager* pm) { pm_ = pm; }
  void set_submit_fn(OrderSubmitFn fn) { submit_ = std::move(fn); }
  void set_cancel_fn(OrderCancelFn fn) { cancel_ = std::move(fn); }
  void set_replace_fn(OrderReplaceFn fn) { replace_ = std::move(fn); }

  /// Allocate client order id (monotonic).
  [[nodiscard]] OrderId next_client_id() noexcept {
    return next_id_.fetch_add(1, std::memory_order_relaxed);
  }

  /// Submit new order. Returns client_order_id or 0 on failure.
  OrderId place(OrderRequest req);

  /// Cancel by client id.
  bool cancel(OrderId client_order_id);

  /// Cancel-replace: cancel existing and place new atomically from OM view.
  OrderId cancel_replace(OrderId client_order_id, OrderRequest new_req);

  /// Cancel all open orders for symbol (0 = all symbols).
  std::size_t cancel_all(SymbolId symbol = 0);

  [[nodiscard]] const OrderState* find(OrderId client_order_id) const;
  [[nodiscard]] std::vector<OrderId> open_orders(SymbolId symbol = 0) const;
  [[nodiscard]] std::size_t open_count() const { return open_.size(); }

  /// Exchange callbacks
  void on_ack(const OrderAckEvent& ack);
  void on_reject(const OrderRejectEvent& rej);
  void on_fill(const Fill& fill);
  void on_cancel_ack(const OrderCancelAckEvent& ack);

  void on_event(const Event& event) override;

  /// Smart order routing helpers — normalize type/TIF.
  static void normalize_request(OrderRequest& req);

private:
  void erase_if_terminal(OrderId id);

  EventEngine* bus_{nullptr};
  PositionManager* pm_{nullptr};
  OrderSubmitFn submit_;
  OrderCancelFn cancel_;
  OrderReplaceFn replace_;
  std::atomic<OrderId> next_id_{1};
  std::unordered_map<OrderId, OrderState> orders_;
  std::unordered_map<OrderId, OrderId> open_;  // client_id -> client_id (set)
  /// Fills already applied to position (avoid double-count via bus re-entry).
  std::unordered_map<TradeId, bool> applied_fill_keys_;
};

}  // namespace hft
