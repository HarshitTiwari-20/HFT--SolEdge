#pragma once

#include "hft/core/config.hpp"
#include "hft/core/types.hpp"
#include "hft/market_data/market_data_engine.hpp"
#include "hft/execution/order_manager.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace hft {

/// Abstract exchange interface for MD + trading.
class IExchangeAdapter {
public:
  virtual ~IExchangeAdapter() = default;

  virtual void configure(const ExchangeConfig& cfg) = 0;
  virtual bool connect() = 0;
  virtual void disconnect() = 0;
  [[nodiscard]] virtual bool connected() const = 0;

  virtual void subscribe_book(SymbolId id, const std::string& market_symbol) = 0;
  virtual void subscribe_trades(SymbolId id, const std::string& market_symbol) = 0;
  virtual void request_snapshot(SymbolId id) = 0;

  virtual bool place_order(const OrderRequest& req) = 0;
  virtual bool cancel_order(OrderId client_id, OrderId exchange_id) = 0;
  virtual bool replace_order(OrderId client_id, const OrderRequest& new_req) = 0;

  virtual void set_market_data_engine(MarketDataEngine* md) = 0;
  virtual void set_order_callbacks(OrderManager* om) = 0;

  [[nodiscard]] virtual ExchangeId exchange_id() const = 0;
  [[nodiscard]] virtual std::string name() const = 0;

  /// Human-readable venue (testnet/mainnet).
  [[nodiscard]] virtual std::string venue_label() const { return name(); }
};

/// Simulated exchange for paper trading / unit tests (no network).
class SimulatorExchange : public IExchangeAdapter {
public:
  void configure(const ExchangeConfig& cfg) override { cfg_ = cfg; }
  bool connect() override {
    connected_ = true;
    return true;
  }
  void disconnect() override { connected_ = false; }
  bool connected() const override { return connected_; }

  void subscribe_book(SymbolId id, const std::string&) override { symbols_.push_back(id); }
  void subscribe_trades(SymbolId id, const std::string&) override { (void)id; }
  void request_snapshot(SymbolId id) override { (void)id; }

  bool place_order(const OrderRequest& req) override;
  bool cancel_order(OrderId client_id, OrderId exchange_id) override;
  bool replace_order(OrderId client_id, const OrderRequest& new_req) override;

  void set_market_data_engine(MarketDataEngine* md) override { md_ = md; }
  void set_order_callbacks(OrderManager* om) override { om_ = om; }

  ExchangeId exchange_id() const override { return ExchangeId::Simulator; }
  std::string name() const override { return "simulator"; }
  std::string venue_label() const override { return "Paper Simulator"; }

  void match_against_book(SymbolId symbol);
  void inject_snapshot(const BookSnapshotEvent& snap);
  void inject_trade(const TradeTick& trade);

  void set_latency_ns(std::int64_t ns) { latency_ns_ = ns; }
  void set_fill_probability(double p) { fill_prob_ = p; }

private:
  ExchangeConfig cfg_{};
  MarketDataEngine* md_{nullptr};
  OrderManager* om_{nullptr};
  bool connected_{false};
  std::vector<SymbolId> symbols_;
  std::int64_t latency_ns_{0};
  double fill_prob_{1.0};
  OrderId next_exch_id_{1};
  std::vector<OrderRequest> resting_;
};

/// Binance USD-M Futures — testnet or mainnet.
/// REST place/cancel via signed requests (curl + OpenSSL HMAC).
/// Public book snapshot via REST. Full WS streaming can be added later.
class BinanceFuturesAdapter : public IExchangeAdapter {
public:
  void configure(const ExchangeConfig& cfg) override;
  bool connect() override;
  void disconnect() override;
  bool connected() const override { return connected_.load(); }

  void subscribe_book(SymbolId id, const std::string& market_symbol) override;
  void subscribe_trades(SymbolId id, const std::string& market_symbol) override;
  void request_snapshot(SymbolId id) override;

  bool place_order(const OrderRequest& req) override;
  bool cancel_order(OrderId client_id, OrderId exchange_id) override;
  bool replace_order(OrderId client_id, const OrderRequest& new_req) override;

  void set_market_data_engine(MarketDataEngine* md) override { md_ = md; }
  void set_order_callbacks(OrderManager* om) override { om_ = om; }

  ExchangeId exchange_id() const override { return ExchangeId::BinanceFutures; }
  std::string name() const override { return cfg_.testnet ? "binance_futures_testnet" : "binance_futures_mainnet"; }
  std::string venue_label() const override {
    return cfg_.testnet ? "Binance Futures TESTNET" : "Binance Futures MAINNET";
  }

  /// Server time ms (for signed requests).
  [[nodiscard]] std::int64_t server_time_ms();

private:
  std::string sign(const std::string& query) const;
  bool signed_request(std::string_view method, std::string_view path,
                      std::string query, std::string& response_body, int& status);
  std::string resolve_symbol(SymbolId id) const;
  void emit_reject(OrderId cid, const std::string& reason);
  void emit_ack(OrderId cid, OrderId eid, OrderStatus st);

  ExchangeConfig cfg_{};
  MarketDataEngine* md_{nullptr};
  OrderManager* om_{nullptr};
  std::atomic<bool> connected_{false};
  std::atomic<bool> stop_{false};
  std::thread heartbeat_thread_;
  std::string api_key_;
  std::string api_secret_;
  std::unordered_map<SymbolId, std::string> symbol_names_;
  std::unordered_map<std::string, SymbolId> name_to_id_;
};

/// Coinbase Exchange API — sandbox (testnet=true) or mainnet.
/// Auth: CB-ACCESS-KEY / SIGN / TIMESTAMP / PASSPHRASE (HMAC-SHA256 base64).
class CoinbaseDerivAdapter : public IExchangeAdapter {
public:
  void configure(const ExchangeConfig& cfg) override;
  bool connect() override;
  void disconnect() override;
  bool connected() const override { return connected_.load(); }

  void subscribe_book(SymbolId id, const std::string& market_symbol) override;
  void subscribe_trades(SymbolId id, const std::string& market_symbol) override;
  void request_snapshot(SymbolId id) override;

  bool place_order(const OrderRequest& req) override;
  bool cancel_order(OrderId client_id, OrderId exchange_id) override;
  bool replace_order(OrderId client_id, const OrderRequest& new_req) override;

  void set_market_data_engine(MarketDataEngine* md) override { md_ = md; }
  void set_order_callbacks(OrderManager* om) override { om_ = om; }

  ExchangeId exchange_id() const override { return ExchangeId::CoinbaseDeriv; }
  std::string name() const override { return cfg_.testnet ? "coinbase_sandbox" : "coinbase_mainnet"; }
  std::string venue_label() const override {
    return cfg_.testnet ? "Coinbase Exchange SANDBOX" : "Coinbase Exchange MAINNET";
  }

private:
  std::string sign(std::string_view timestamp, std::string_view method,
                   std::string_view path, std::string_view body) const;
  bool private_request(std::string_view method, std::string_view path,
                       std::string_view body, std::string& response_body, int& status);
  std::string resolve_symbol(SymbolId id) const;
  void emit_reject(OrderId cid, const std::string& reason);
  void emit_ack(OrderId cid, const std::string& eid);

  ExchangeConfig cfg_{};
  MarketDataEngine* md_{nullptr};
  OrderManager* om_{nullptr};
  std::atomic<bool> connected_{false};
  std::string api_key_;
  std::string api_secret_;   // base64-decoded secret used as HMAC key bytes? Coinbase uses secret as base64
  std::string api_passphrase_;
  std::string passphrase_env_{"HFT_API_PASSPHRASE"};
  std::unordered_map<SymbolId, std::string> symbol_names_;
};

/// CoinDCX is intentionally not implemented here (separate project).
class CoinDCXDerivAdapter : public IExchangeAdapter {
public:
  void configure(const ExchangeConfig& cfg) override { cfg_ = cfg; }
  bool connect() override;
  void disconnect() override { connected_ = false; }
  bool connected() const override { return connected_; }
  void subscribe_book(SymbolId, const std::string&) override {}
  void subscribe_trades(SymbolId, const std::string&) override {}
  void request_snapshot(SymbolId) override {}
  bool place_order(const OrderRequest&) override { return false; }
  bool cancel_order(OrderId, OrderId) override { return false; }
  bool replace_order(OrderId, const OrderRequest&) override { return false; }
  void set_market_data_engine(MarketDataEngine* md) override { md_ = md; }
  void set_order_callbacks(OrderManager* om) override { om_ = om; }
  ExchangeId exchange_id() const override { return ExchangeId::CoinDCXDeriv; }
  std::string name() const override { return "coindcx_unsupported"; }
  std::string venue_label() const override { return "CoinDCX (use separate project)"; }

private:
  ExchangeConfig cfg_{};
  MarketDataEngine* md_{nullptr};
  OrderManager* om_{nullptr};
  bool connected_{false};
};

[[nodiscard]] std::unique_ptr<IExchangeAdapter> make_exchange(ExchangeId id);
[[nodiscard]] std::unique_ptr<IExchangeAdapter> make_exchange(const ExchangeConfig& cfg);

}  // namespace hft
