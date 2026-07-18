#include "hft/execution/order_manager.hpp"
#include "hft/core/logger.hpp"

namespace hft {

OrderManager::OrderManager(std::size_t /*pool_size*/) {}

void OrderManager::normalize_request(OrderRequest& req) {
  if (req.post_only || req.type == OrderType::PostOnly) {
    req.type = OrderType::PostOnly;
    req.tif = TimeInForce::GTX;
    req.post_only = true;
  } else if (req.type == OrderType::IOC) {
    req.tif = TimeInForce::IOC;
  } else if (req.type == OrderType::FOK) {
    req.tif = TimeInForce::FOK;
  } else if (req.type == OrderType::Market) {
    req.tif = TimeInForce::IOC;
    req.price = 0;
  } else if (req.tif == TimeInForce::GTC) {
    // default limit GTC
  }
  if (req.created_ts_ns == 0) req.created_ts_ns = now_ns_steady();
}

OrderId OrderManager::place(OrderRequest req) {
  normalize_request(req);
  if (req.client_order_id == 0) req.client_order_id = next_client_id();
  if (req.qty <= 0) {
    HFT_LOG_WARN("OrderManager", "reject place: qty<=0 id=%llu",
                 static_cast<unsigned long long>(req.client_order_id));
    return 0;
  }
  if (req.type != OrderType::Market && req.price <= 0) {
    HFT_LOG_WARN("OrderManager", "reject place: invalid price id=%llu",
                 static_cast<unsigned long long>(req.client_order_id));
    return 0;
  }

  OrderState st;
  st.req = req;
  st.status = OrderStatus::PendingNew;
  st.leaves_qty = req.qty;
  st.filled_qty = 0;
  st.last_update_ts_ns = now_ns_steady();
  orders_[req.client_order_id] = st;
  open_[req.client_order_id] = req.client_order_id;

  if (submit_) {
    if (!submit_(req)) {
      st.status = OrderStatus::Rejected;
      std::snprintf(st.reject_reason, sizeof(st.reject_reason), "submit failed");
      orders_[req.client_order_id] = st;
      open_.erase(req.client_order_id);
      return 0;
    }
  }
  return req.client_order_id;
}

bool OrderManager::cancel(OrderId client_order_id) {
  auto it = orders_.find(client_order_id);
  if (it == orders_.end()) return false;
  auto& st = it->second;
  if (st.status == OrderStatus::Filled || st.status == OrderStatus::Cancelled ||
      st.status == OrderStatus::Rejected) {
    return false;
  }
  st.status = OrderStatus::PendingCancel;
  st.last_update_ts_ns = now_ns_steady();
  if (cancel_) {
    return cancel_(client_order_id, st.req.exchange_order_id);
  }
  // Local cancel if no exchange (paper)
  st.status = OrderStatus::Cancelled;
  open_.erase(client_order_id);
  return true;
}

OrderId OrderManager::cancel_replace(OrderId client_order_id, OrderRequest new_req) {
  auto it = orders_.find(client_order_id);
  if (it == orders_.end()) return 0;

  // Prefer native replace if available
  if (replace_) {
    normalize_request(new_req);
    if (new_req.client_order_id == 0) new_req.client_order_id = next_client_id();
    new_req.strategy_id = it->second.req.strategy_id;
    new_req.symbol = it->second.req.symbol;
    if (replace_(client_order_id, new_req)) {
      // Mark old pending cancel, track new
      it->second.status = OrderStatus::PendingCancel;
      OrderState st;
      st.req = new_req;
      st.status = OrderStatus::PendingNew;
      st.leaves_qty = new_req.qty;
      st.last_update_ts_ns = now_ns_steady();
      orders_[new_req.client_order_id] = st;
      open_[new_req.client_order_id] = new_req.client_order_id;
      return new_req.client_order_id;
    }
  }

  // Fallback: cancel then place
  cancel(client_order_id);
  new_req.strategy_id = it->second.req.strategy_id;
  new_req.symbol = it->second.req.symbol;
  return place(new_req);
}

std::size_t OrderManager::cancel_all(SymbolId symbol) {
  std::vector<OrderId> ids;
  ids.reserve(open_.size());
  for (const auto& [cid, _] : open_) {
    auto it = orders_.find(cid);
    if (it == orders_.end()) continue;
    if (symbol != 0 && it->second.req.symbol != symbol) continue;
    ids.push_back(cid);
  }
  std::size_t n = 0;
  for (auto id : ids) {
    if (cancel(id)) ++n;
  }
  return n;
}

const OrderState* OrderManager::find(OrderId client_order_id) const {
  auto it = orders_.find(client_order_id);
  return it == orders_.end() ? nullptr : &it->second;
}

std::vector<OrderId> OrderManager::open_orders(SymbolId symbol) const {
  std::vector<OrderId> out;
  for (const auto& [cid, _] : open_) {
    auto it = orders_.find(cid);
    if (it == orders_.end()) continue;
    if (symbol != 0 && it->second.req.symbol != symbol) continue;
    out.push_back(cid);
  }
  return out;
}

void OrderManager::on_ack(const OrderAckEvent& ack) {
  auto it = orders_.find(ack.client_order_id);
  if (it == orders_.end()) return;
  it->second.req.exchange_order_id = ack.exchange_order_id;
  it->second.status = ack.status;
  it->second.last_update_ts_ns = ack.ts_ns ? ack.ts_ns : now_ns_steady();
  if (it->second.status == OrderStatus::New ||
      it->second.status == OrderStatus::PartiallyFilled) {
    open_[ack.client_order_id] = ack.client_order_id;
  }
}

void OrderManager::on_reject(const OrderRejectEvent& rej) {
  auto it = orders_.find(rej.client_order_id);
  if (it == orders_.end()) return;
  it->second.status = OrderStatus::Rejected;
  std::snprintf(it->second.reject_reason, sizeof(it->second.reject_reason), "%s", rej.reason);
  it->second.last_update_ts_ns = rej.ts_ns ? rej.ts_ns : now_ns_steady();
  open_.erase(rej.client_order_id);
}

void OrderManager::on_fill(const Fill& fill) {
  // Deduplicate: exchange path calls on_fill directly; bus must not re-apply.
  // Key = client_order_id XOR trade_id (trade_id may be 0 — use fill seq via price/qty/ts)
  const TradeId dedupe_key =
      fill.trade_id != 0
          ? fill.trade_id
          : (static_cast<TradeId>(fill.client_order_id) << 32) ^
                static_cast<TradeId>(fill.qty) ^ static_cast<TradeId>(fill.local_ts_ns);
  if (applied_fill_keys_.count(dedupe_key)) {
    return;
  }
  applied_fill_keys_[dedupe_key] = true;
  if (applied_fill_keys_.size() > 100000) {
    applied_fill_keys_.clear();  // bound memory; rare in practice
  }

  auto it = orders_.find(fill.client_order_id);
  if (it != orders_.end()) {
    auto& st = it->second;
    const auto new_filled = st.filled_qty + fill.qty;
    if (new_filled > 0) {
      st.avg_fill_price =
          static_cast<Price>((static_cast<std::int64_t>(st.avg_fill_price) * st.filled_qty +
                              static_cast<std::int64_t>(fill.price) * fill.qty) /
                             new_filled);
    }
    st.filled_qty = new_filled;
    st.leaves_qty = st.req.qty - st.filled_qty;
    if (st.leaves_qty < 0) st.leaves_qty = 0;
    st.status = (st.leaves_qty == 0) ? OrderStatus::Filled : OrderStatus::PartiallyFilled;
    st.last_update_ts_ns = fill.local_ts_ns ? fill.local_ts_ns : now_ns_steady();
    if (st.status == OrderStatus::Filled) open_.erase(fill.client_order_id);
  }

  // Synchronous position update so the next risk check sees current inventory.
  if (pm_) {
    pm_->on_fill(fill, fill.price);
  }

  if (bus_) {
    Event e = Event::make(EventType::OrderFill);
    e.payload.order_fill.fill = fill;
    (void)bus_->publish(e);
  }
}

void OrderManager::on_cancel_ack(const OrderCancelAckEvent& ack) {
  auto it = orders_.find(ack.client_order_id);
  if (it == orders_.end()) return;
  it->second.status = OrderStatus::Cancelled;
  it->second.last_update_ts_ns = ack.ts_ns ? ack.ts_ns : now_ns_steady();
  open_.erase(ack.client_order_id);
}

void OrderManager::on_event(const Event& event) {
  switch (event.type) {
    case EventType::OrderAck:
      on_ack(event.payload.order_ack);
      break;
    case EventType::OrderReject:
      on_reject(event.payload.order_reject);
      break;
    case EventType::OrderFill:
      // Fills are applied in on_fill() when the exchange/simulator reports them.
      // Do NOT re-apply here — that double-counted position and blew past risk limits.
      break;
    case EventType::OrderCancelAck:
      on_cancel_ack(event.payload.order_cancel);
      break;
    default:
      break;
  }
}

void OrderManager::erase_if_terminal(OrderId id) {
  auto it = orders_.find(id);
  if (it == orders_.end()) return;
  const auto s = it->second.status;
  if (s == OrderStatus::Filled || s == OrderStatus::Cancelled || s == OrderStatus::Rejected) {
    open_.erase(id);
  }
}

}  // namespace hft
