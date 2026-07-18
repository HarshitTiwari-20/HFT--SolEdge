#include "hft/exchange/exchange_adapter.hpp"
#include "hft/core/logger.hpp"

#include <algorithm>
#include <cstdlib>

namespace hft {

bool SimulatorExchange::place_order(const OrderRequest& req) {
  if (!connected_) return false;
  OrderRequest r = req;
  r.exchange_order_id = next_exch_id_++;

  if (om_) {
    OrderAckEvent ack;
    ack.client_order_id = r.client_order_id;
    ack.exchange_order_id = r.exchange_order_id;
    ack.status = OrderStatus::New;
    ack.ts_ns = now_ns_steady() + latency_ns_;
    om_->on_ack(ack);
  }

  // Market / IOC / FOK — try immediate match
  if (r.type == OrderType::Market || r.type == OrderType::IOC || r.type == OrderType::FOK) {
    if (!md_) return true;
    auto* bk = md_->book(r.symbol);
    if (!bk) return true;
    const auto bbo = bk->bbo();
    if (!bbo.valid()) return true;

    Price fill_px = 0;
    Qty avail = 0;
    if (r.side == Side::Buy) {
      fill_px = bbo.ask;
      avail = bbo.ask_qty;
      if (r.type != OrderType::Market && r.price > 0 && r.price < fill_px) {
        // IOC limit not marketable
        if (om_) {
          OrderCancelAckEvent c;
          c.client_order_id = r.client_order_id;
          c.exchange_order_id = r.exchange_order_id;
          c.ts_ns = now_ns_steady();
          om_->on_cancel_ack(c);
        }
        return true;
      }
    } else {
      fill_px = bbo.bid;
      avail = bbo.bid_qty;
      if (r.type != OrderType::Market && r.price > 0 && r.price > fill_px) {
        if (om_) {
          OrderCancelAckEvent c;
          c.client_order_id = r.client_order_id;
          c.exchange_order_id = r.exchange_order_id;
          c.ts_ns = now_ns_steady();
          om_->on_cancel_ack(c);
        }
        return true;
      }
    }

    Qty fill_qty = std::min(r.qty, avail > 0 ? avail : r.qty);
    if (r.type == OrderType::FOK && fill_qty < r.qty) {
      if (om_) {
        OrderCancelAckEvent c;
        c.client_order_id = r.client_order_id;
        c.exchange_order_id = r.exchange_order_id;
        c.ts_ns = now_ns_steady();
        om_->on_cancel_ack(c);
      }
      return true;
    }

    if (fill_prob_ < 1.0) {
      const double u = static_cast<double>(std::rand()) / RAND_MAX;
      if (u > fill_prob_) fill_qty = 0;
    }

    if (fill_qty > 0 && om_) {
      Fill f;
      f.client_order_id = r.client_order_id;
      f.exchange_order_id = r.exchange_order_id;
      f.symbol = r.symbol;
      f.strategy_id = r.strategy_id;
      f.side = r.side;
      f.price = fill_px;
      f.qty = fill_qty;
      f.liquidity = LiquidityFlag::Taker;
      f.local_ts_ns = now_ns_steady() + latency_ns_;
      f.fee = price_to_double(fill_px) * qty_to_double(fill_qty) * 0.0002;
      om_->on_fill(f);
    }
    return true;
  }

  // Resting limit / post-only
  if (r.post_only || r.type == OrderType::PostOnly) {
    if (md_) {
      auto* bk = md_->book(r.symbol);
      if (bk) {
        const auto bbo = bk->bbo();
        if (bbo.valid()) {
          if (r.side == Side::Buy && r.price >= bbo.ask) return false;  // would take
          if (r.side == Side::Sell && r.price <= bbo.bid) return false;
        }
      }
    }
  }
  resting_.push_back(r);
  return true;
}

bool SimulatorExchange::cancel_order(OrderId client_id, OrderId) {
  auto it = std::remove_if(resting_.begin(), resting_.end(),
                           [&](const OrderRequest& r) { return r.client_order_id == client_id; });
  const bool found = it != resting_.end();
  resting_.erase(it, resting_.end());
  if (found && om_) {
    OrderCancelAckEvent c;
    c.client_order_id = client_id;
    c.ts_ns = now_ns_steady();
    om_->on_cancel_ack(c);
  }
  return found;
}

bool SimulatorExchange::replace_order(OrderId client_id, const OrderRequest& new_req) {
  cancel_order(client_id, 0);
  return place_order(new_req);
}

void SimulatorExchange::match_against_book(SymbolId symbol) {
  if (!md_ || !om_) return;
  auto* bk = md_->book(symbol);
  if (!bk) return;
  const auto bbo = bk->bbo();
  if (!bbo.valid()) return;

  std::vector<OrderRequest> still;
  still.reserve(resting_.size());
  for (auto& r : resting_) {
    if (r.symbol != symbol) {
      still.push_back(r);
      continue;
    }
    bool filled = false;
    if (r.side == Side::Buy && r.price >= bbo.ask) {
      Fill f;
      f.client_order_id = r.client_order_id;
      f.exchange_order_id = r.exchange_order_id;
      f.symbol = r.symbol;
      f.strategy_id = r.strategy_id;
      f.side = r.side;
      f.price = bbo.ask;
      f.qty = r.qty;
      f.liquidity = LiquidityFlag::Taker;
      f.local_ts_ns = now_ns_steady();
      om_->on_fill(f);
      filled = true;
    } else if (r.side == Side::Sell && r.price <= bbo.bid) {
      Fill f;
      f.client_order_id = r.client_order_id;
      f.exchange_order_id = r.exchange_order_id;
      f.symbol = r.symbol;
      f.strategy_id = r.strategy_id;
      f.side = r.side;
      f.price = bbo.bid;
      f.qty = r.qty;
      f.liquidity = LiquidityFlag::Taker;
      f.local_ts_ns = now_ns_steady();
      om_->on_fill(f);
      filled = true;
    }
    // Maker fill when trade prints through our price handled via inject_trade path
    if (!filled) still.push_back(r);
  }
  resting_.swap(still);
}

void SimulatorExchange::inject_snapshot(const BookSnapshotEvent& snap) {
  if (md_) md_->on_snapshot(snap);
}

void SimulatorExchange::inject_trade(const TradeTick& trade) {
  if (md_) md_->on_trade(trade);
  // Fill resting orders if trade price crosses
  if (!om_) return;
  std::vector<OrderRequest> still;
  for (auto& r : resting_) {
    if (r.symbol != trade.symbol) {
      still.push_back(r);
      continue;
    }
    bool hit = false;
    if (r.side == Side::Buy && trade.aggressor == Side::Sell && trade.price <= r.price) {
      hit = true;
    }
    if (r.side == Side::Sell && trade.aggressor == Side::Buy && trade.price >= r.price) {
      hit = true;
    }
    if (hit) {
      // Queue simulation: partial fill proportional to trade size
      Qty fq = std::min(r.qty, trade.qty);
      Fill f;
      f.client_order_id = r.client_order_id;
      f.exchange_order_id = r.exchange_order_id;
      f.symbol = r.symbol;
      f.strategy_id = r.strategy_id;
      f.side = r.side;
      f.price = r.price;
      f.qty = fq;
      f.liquidity = LiquidityFlag::Maker;
      f.local_ts_ns = trade.local_ts_ns;
      f.fee = -price_to_double(r.price) * qty_to_double(fq) * 0.00005;  // rebate
      om_->on_fill(f);
      r.qty -= fq;
      if (r.qty > 0) still.push_back(r);
    } else {
      still.push_back(r);
    }
  }
  resting_.swap(still);
}

}  // namespace hft
