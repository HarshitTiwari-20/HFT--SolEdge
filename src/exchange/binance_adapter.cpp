#include "hft/exchange/exchange_adapter.hpp"
#include "hft/exchange/endpoints.hpp"
#include "hft/net/crypto_http.hpp"
#include "hft/core/logger.hpp"
#include "hft/core/types.hpp"

#include <chrono>
#include <cstdlib>
#include <functional>
#include <sstream>
#include <vector>

namespace hft {
namespace {

std::string tif_str(TimeInForce t) {
  switch (t) {
    case TimeInForce::IOC: return "IOC";
    case TimeInForce::FOK: return "FOK";
    case TimeInForce::GTX: return "GTX";
    default: return "GTC";
  }
}

std::string type_str(const OrderRequest& r) {
  if (r.post_only || r.type == OrderType::PostOnly) return "LIMIT";
  switch (r.type) {
    case OrderType::Market: return "MARKET";
    case OrderType::IOC:
    case OrderType::FOK:
    case OrderType::Limit:
    default: return "LIMIT";
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// Binance
// ---------------------------------------------------------------------------
void BinanceFuturesAdapter::configure(const ExchangeConfig& cfg) {
  cfg_ = cfg;
  cfg_.id = ExchangeId::BinanceFutures;
  apply_exchange_defaults(cfg_, true);
  if (const char* k = std::getenv(cfg_.api_key_env.c_str())) api_key_ = k;
  if (const char* s = std::getenv(cfg_.api_secret_env.c_str())) api_secret_ = s;
}

bool BinanceFuturesAdapter::connect() {
  HFT_LOG_INFO("Binance", "connecting %s rest=%s ws=%s",
               venue_label().c_str(), cfg_.rest_base.c_str(), cfg_.ws_base.c_str());

  // Public ping
  auto ping = net::http_get(cfg_.rest_base + "/fapi/v1/ping");
  if (!ping.ok() && ping.status != 200) {
    HFT_LOG_ERROR("Binance", "ping failed status=%d err=%s body=%s",
                  ping.status, ping.error.c_str(), ping.body.c_str());
    // Still allow connect if network blocked; signed ops will fail later
  } else {
    HFT_LOG_INFO("Binance", "ping ok");
  }

  if (api_key_.empty() || api_secret_.empty()) {
    HFT_LOG_WARN("Binance",
                 "missing credentials env %s / %s — public MD only; orders will fail",
                 cfg_.api_key_env.c_str(), cfg_.api_secret_env.c_str());
  } else {
    auto t = server_time_ms();
    HFT_LOG_INFO("Binance", "credentials loaded serverTime≈%lld",
                 static_cast<long long>(t));
  }

  connected_.store(true);
  stop_.store(false);
  heartbeat_thread_ = std::thread([this] {
    while (!stop_.load()) {
      std::this_thread::sleep_for(std::chrono::seconds(
          cfg_.heartbeat_sec > 0 ? cfg_.heartbeat_sec : 15));
      if (stop_.load()) break;
      auto p = net::http_get(cfg_.rest_base + "/fapi/v1/ping");
      if (!p.ok() && p.status != 200) {
        HFT_LOG_WARN("Binance", "heartbeat ping failed status=%d", p.status);
      }
    }
  });
  return true;
}

void BinanceFuturesAdapter::disconnect() {
  stop_.store(true);
  connected_.store(false);
  if (heartbeat_thread_.joinable()) heartbeat_thread_.join();
  HFT_LOG_INFO("Binance", "disconnected");
}

void BinanceFuturesAdapter::subscribe_book(SymbolId id, const std::string& market_symbol) {
  symbol_names_[id] = market_symbol;
  name_to_id_[market_symbol] = id;
  HFT_LOG_INFO("Binance", "subscribe book %s", market_symbol.c_str());
}

void BinanceFuturesAdapter::subscribe_trades(SymbolId id, const std::string& market_symbol) {
  symbol_names_[id] = market_symbol;
  name_to_id_[market_symbol] = id;
  HFT_LOG_INFO("Binance", "subscribe trades %s", market_symbol.c_str());
}

void BinanceFuturesAdapter::request_snapshot(SymbolId id) {
  auto it = symbol_names_.find(id);
  if (it == symbol_names_.end() || !md_) return;
  const std::string& sym = it->second;
  const std::string url =
      cfg_.rest_base + "/fapi/v1/depth?symbol=" + sym + "&limit=20";
  auto res = net::http_get(url);
  if (!res.ok()) {
    HFT_LOG_WARN("Binance", "depth snapshot failed %s status=%d body=%s",
                 sym.c_str(), res.status, res.body.substr(0, 200).c_str());
    return;
  }

  // Very small parser for "bids":[["px","qty"],...] "asks":[...]
  BookSnapshotEvent snap;
  snap.symbol = id;
  snap.seq = static_cast<SeqNum>(net::json_int_field(res.body, "lastUpdateId", 0));
  snap.local_ts_ns = now_ns_steady();
  snap.exchange_ts_ns = snap.local_ts_ns;

  auto parse_side = [&](std::string_view key, bool is_bid) {
    auto p = res.body.find("\"" + std::string(key) + "\"");
    if (p == std::string::npos) return;
    p = res.body.find('[', p);
    if (p == std::string::npos) return;
    int count = 0;
    while (count < static_cast<int>(BookSnapshotEvent::kInlineLevels)) {
      auto a = res.body.find('[', p + 1);
      if (a == std::string::npos) break;
      auto q1 = res.body.find('"', a);
      if (q1 == std::string::npos) break;
      auto q2 = res.body.find('"', q1 + 1);
      if (q2 == std::string::npos) break;
      auto q3 = res.body.find('"', q2 + 1);
      if (q3 == std::string::npos) break;
      auto q4 = res.body.find('"', q3 + 1);
      if (q4 == std::string::npos) break;
      const double px = std::stod(std::string(res.body.substr(q1 + 1, q2 - q1 - 1)));
      const double qty = std::stod(std::string(res.body.substr(q3 + 1, q4 - q3 - 1)));
      PriceLevel lv{price_from_double(px), qty_from_double(qty), 1};
      if (is_bid) snap.bids[static_cast<std::size_t>(count)] = lv;
      else snap.asks[static_cast<std::size_t>(count)] = lv;
      ++count;
      p = q4;
      // end of levels array for this side
      auto next = res.body.find('[', q4);
      auto close = res.body.find(']', q4);
      if (close != std::string::npos && (next == std::string::npos || close < next)) {
        // might be end of outer array element
      }
      // stop if we left the side array — heuristic: "asks" after bids
      if (is_bid) {
        auto asks_pos = res.body.find("\"asks\"", q4);
        if (asks_pos != std::string::npos && next != std::string::npos && next > asks_pos) break;
      }
    }
    if (is_bid) snap.bid_count = static_cast<std::uint16_t>(count);
    else snap.ask_count = static_cast<std::uint16_t>(count);
  };

  parse_side("bids", true);
  parse_side("asks", false);
  if (snap.bid_count > 0 && snap.ask_count > 0) {
    md_->on_snapshot(snap);
    HFT_LOG_INFO("Binance", "snapshot %s bids=%u asks=%u mid≈%.4f",
                 sym.c_str(), snap.bid_count, snap.ask_count,
                 price_to_double((snap.bids[0].price + snap.asks[0].price) / 2));
  }
}

std::int64_t BinanceFuturesAdapter::server_time_ms() {
  auto res = net::http_get(cfg_.rest_base + "/fapi/v1/time");
  if (!res.ok()) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
  }
  return net::json_int_field(res.body, "serverTime", 0);
}

std::string BinanceFuturesAdapter::sign(const std::string& query) const {
  return net::hmac_sha256_hex(api_secret_, query);
}

bool BinanceFuturesAdapter::signed_request(std::string_view method, std::string_view path,
                                           std::string query, std::string& response_body,
                                           int& status) {
  if (api_key_.empty() || api_secret_.empty()) {
    response_body = "missing api key/secret";
    status = 0;
    return false;
  }
  const auto ts = server_time_ms();
  if (!query.empty()) query += "&";
  query += "timestamp=" + std::to_string(ts) + "&recvWindow=5000";
  const auto sig = sign(query);
  query += "&signature=" + sig;

  const std::string url = cfg_.rest_base + std::string(path) + "?" + query;
  std::vector<std::string> headers = {
      "X-MBX-APIKEY: " + api_key_,
      "Content-Type: application/x-www-form-urlencoded",
  };

  net::HttpResult res;
  if (method == "GET") {
    res = net::http_get(url, headers);
  } else if (method == "DELETE") {
    res = net::http_delete(url, headers);
  } else {
    // POST with query as body also works for Binance; use query-in-URL style
    res = net::http_request("POST", url, headers, {}, 15);
  }
  response_body = res.body;
  status = res.status;
  return res.ok();
}

std::string BinanceFuturesAdapter::resolve_symbol(SymbolId id) const {
  auto it = symbol_names_.find(id);
  return it == symbol_names_.end() ? std::string{} : it->second;
}

void BinanceFuturesAdapter::emit_reject(OrderId cid, const std::string& reason) {
  if (!om_) return;
  OrderRejectEvent rej;
  rej.client_order_id = cid;
  std::snprintf(rej.reason, sizeof(rej.reason), "%s", reason.c_str());
  rej.ts_ns = now_ns_steady();
  om_->on_reject(rej);
}

void BinanceFuturesAdapter::emit_ack(OrderId cid, OrderId eid, OrderStatus st) {
  if (!om_) return;
  OrderAckEvent ack;
  ack.client_order_id = cid;
  ack.exchange_order_id = eid;
  ack.status = st;
  ack.ts_ns = now_ns_steady();
  om_->on_ack(ack);
}

bool BinanceFuturesAdapter::place_order(const OrderRequest& req) {
  if (!connected_.load()) return false;
  const auto sym = resolve_symbol(req.symbol);
  if (sym.empty()) {
    emit_reject(req.client_order_id, "unknown symbol");
    return false;
  }

  std::ostringstream q;
  q << "symbol=" << sym;
  q << "&side=" << (req.side == Side::Buy ? "BUY" : "SELL");
  q << "&type=" << type_str(req);
  q << "&quantity=" << qty_to_double(req.qty);
  q << "&newClientOrderId=" << req.client_order_id;

  const bool is_market = req.type == OrderType::Market;
  if (!is_market) {
    q << "&price=" << price_to_double(req.price);
    q << "&timeInForce=" << tif_str(req.post_only ? TimeInForce::GTX : req.tif);
  }
  if (req.reduce_only) q << "&reduceOnly=true";

  std::string body;
  int status = 0;
  const bool ok = signed_request("POST", "/fapi/v1/order", q.str(), body, status);
  HFT_LOG_INFO("Binance", "place %s %s qty=%.4f px=%.4f status=%d body=%.200s",
               to_string(req.side), sym.c_str(), qty_to_double(req.qty),
               price_to_double(req.price), status, body.c_str());

  if (!ok) {
    const auto msg = net::json_string_field(body, "msg");
    emit_reject(req.client_order_id, msg.empty() ? body.substr(0, 60) : msg);
    return false;
  }

  const auto eid = static_cast<OrderId>(net::json_int_field(body, "orderId", 0));
  emit_ack(req.client_order_id, eid, OrderStatus::New);

  // If immediately filled (market), emit fill from response avgPrice/executedQty
  const auto exec_qty = net::json_string_field(body, "executedQty");
  const auto avg_px = net::json_string_field(body, "avgPrice");
  if (!exec_qty.empty() && std::stod(exec_qty) > 0 && om_) {
    Fill f;
    f.client_order_id = req.client_order_id;
    f.exchange_order_id = eid;
    f.symbol = req.symbol;
    f.strategy_id = req.strategy_id;
    f.side = req.side;
    f.qty = qty_from_double(std::stod(exec_qty));
    f.price = avg_px.empty() ? req.price : price_from_double(std::stod(avg_px));
    f.liquidity = LiquidityFlag::Taker;
    f.local_ts_ns = now_ns_steady();
    om_->on_fill(f);
  }
  return true;
}

bool BinanceFuturesAdapter::cancel_order(OrderId client_id, OrderId exchange_id) {
  // Need symbol — scan map is imperfect; use exchange id or client id
  if (symbol_names_.empty()) return false;
  const auto& sym = symbol_names_.begin()->second;
  std::ostringstream q;
  q << "symbol=" << sym;
  if (exchange_id != 0) q << "&orderId=" << exchange_id;
  else q << "&origClientOrderId=" << client_id;

  std::string body;
  int status = 0;
  const bool ok = signed_request("DELETE", "/fapi/v1/order", q.str(), body, status);
  HFT_LOG_INFO("Binance", "cancel cid=%llu status=%d body=%.200s",
               static_cast<unsigned long long>(client_id), status, body.c_str());
  if (ok && om_) {
    OrderCancelAckEvent c;
    c.client_order_id = client_id;
    c.exchange_order_id = exchange_id;
    c.ts_ns = now_ns_steady();
    om_->on_cancel_ack(c);
  }
  return ok;
}

bool BinanceFuturesAdapter::replace_order(OrderId client_id, const OrderRequest& new_req) {
  cancel_order(client_id, 0);
  return place_order(new_req);
}

// ---------------------------------------------------------------------------
// Coinbase Exchange
// ---------------------------------------------------------------------------
void CoinbaseDerivAdapter::configure(const ExchangeConfig& cfg) {
  cfg_ = cfg;
  cfg_.id = ExchangeId::CoinbaseDeriv;
  apply_exchange_defaults(cfg_, true);
  if (const char* k = std::getenv(cfg_.api_key_env.c_str())) api_key_ = k;
  if (const char* s = std::getenv(cfg_.api_secret_env.c_str())) api_secret_ = s;
  // Optional passphrase env (Coinbase Exchange requires it)
  const char* p_env = std::getenv("HFT_API_PASSPHRASE");
  if (!p_env) p_env = std::getenv("COINBASE_PASSPHRASE");
  if (p_env) api_passphrase_ = p_env;
}

bool CoinbaseDerivAdapter::connect() {
  HFT_LOG_INFO("Coinbase", "connecting %s rest=%s", venue_label().c_str(),
               cfg_.rest_base.c_str());
  auto res = net::http_get(cfg_.rest_base + "/time");
  if (res.ok() || res.status == 200) {
    HFT_LOG_INFO("Coinbase", "public /time ok");
  } else {
    HFT_LOG_WARN("Coinbase", "public /time status=%d err=%s", res.status, res.error.c_str());
  }

  if (api_key_.empty() || api_secret_.empty()) {
    HFT_LOG_WARN("Coinbase", "missing %s / %s — public only",
                 cfg_.api_key_env.c_str(), cfg_.api_secret_env.c_str());
  } else if (api_passphrase_.empty()) {
    HFT_LOG_WARN("Coinbase",
                 "missing HFT_API_PASSPHRASE — Exchange API private routes need passphrase");
  } else {
    HFT_LOG_INFO("Coinbase", "credentials + passphrase loaded");
  }
  connected_.store(true);
  return true;
}

void CoinbaseDerivAdapter::disconnect() {
  connected_.store(false);
  HFT_LOG_INFO("Coinbase", "disconnected");
}

void CoinbaseDerivAdapter::subscribe_book(SymbolId id, const std::string& market_symbol) {
  symbol_names_[id] = market_symbol;
  HFT_LOG_INFO("Coinbase", "subscribe book %s", market_symbol.c_str());
}

void CoinbaseDerivAdapter::subscribe_trades(SymbolId id, const std::string& market_symbol) {
  symbol_names_[id] = market_symbol;
}

void CoinbaseDerivAdapter::request_snapshot(SymbolId id) {
  auto it = symbol_names_.find(id);
  if (it == symbol_names_.end() || !md_) return;
  // GET /products/{product_id}/book?level=2
  const std::string url = cfg_.rest_base + "/products/" + it->second + "/book?level=2";
  auto res = net::http_get(url);
  if (!res.ok()) {
    HFT_LOG_WARN("Coinbase", "book snapshot failed %s status=%d", it->second.c_str(), res.status);
    return;
  }
  BookSnapshotEvent snap;
  snap.symbol = id;
  snap.local_ts_ns = now_ns_steady();
  // reuse simple bid/ask parse (same shape as Binance roughly)
  auto parse = [&](const char* key, bool is_bid) {
    auto p = res.body.find(std::string("\"") + key + "\"");
    if (p == std::string::npos) return;
    int count = 0;
    while (count < static_cast<int>(BookSnapshotEvent::kInlineLevels)) {
      auto a = res.body.find('[', p);
      if (a == std::string::npos) break;
      auto q1 = res.body.find('"', a);
      auto q2 = res.body.find('"', q1 + 1);
      auto q3 = res.body.find('"', q2 + 1);
      auto q4 = res.body.find('"', q3 + 1);
      if (q4 == std::string::npos) break;
      double px = std::stod(std::string(res.body.substr(q1 + 1, q2 - q1 - 1)));
      double qty = std::stod(std::string(res.body.substr(q3 + 1, q4 - q3 - 1)));
      PriceLevel lv{price_from_double(px), qty_from_double(qty), 1};
      if (is_bid) snap.bids[static_cast<std::size_t>(count)] = lv;
      else snap.asks[static_cast<std::size_t>(count)] = lv;
      ++count;
      p = q4 + 1;
      if (is_bid && res.body.find("\"asks\"", p) < res.body.find('[', p)) break;
    }
    if (is_bid) snap.bid_count = static_cast<std::uint16_t>(count);
    else snap.ask_count = static_cast<std::uint16_t>(count);
  };
  parse("bids", true);
  parse("asks", false);
  if (snap.bid_count && snap.ask_count) {
    md_->on_snapshot(snap);
    HFT_LOG_INFO("Coinbase", "snapshot %s bids=%u asks=%u", it->second.c_str(),
                 snap.bid_count, snap.ask_count);
  }
}

std::string CoinbaseDerivAdapter::sign(std::string_view timestamp, std::string_view method,
                                       std::string_view path, std::string_view body) const {
  // prehash = timestamp + method + path + body
  const std::string prehash =
      std::string(timestamp) + std::string(method) + std::string(path) + std::string(body);
  // Coinbase secret is base64-encoded; HMAC key = decoded secret.
  // Decode base64 secret roughly:
  std::string key_bytes;
  {
    // use OpenSSL-less simple base64 decode
    static const int T[256] = {
        /* filled at runtime below */
    };
    (void)T;
    auto decode = [](std::string_view in) {
      static const std::string chars =
          "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
      std::string out;
      std::vector<int> T(256, -1);
      for (int i = 0; i < 64; ++i) T[static_cast<unsigned char>(chars[i])] = i;
      int val = 0, valb = -8;
      for (unsigned char c : in) {
        if (T[c] == -1) break;
        val = (val << 6) + T[c];
        valb += 6;
        if (valb >= 0) {
          out.push_back(static_cast<char>((val >> valb) & 0xFF));
          valb -= 8;
        }
      }
      return out;
    };
    key_bytes = decode(api_secret_);
    if (key_bytes.empty()) key_bytes = api_secret_;  // already raw
  }
  return net::hmac_sha256_base64(key_bytes, prehash);
}

bool CoinbaseDerivAdapter::private_request(std::string_view method, std::string_view path,
                                           std::string_view body, std::string& response_body,
                                           int& status) {
  if (api_key_.empty() || api_secret_.empty() || api_passphrase_.empty()) {
    response_body = "missing key/secret/passphrase";
    status = 0;
    return false;
  }
  const auto ts = std::to_string(
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
  const auto sig = sign(ts, method, path, body);
  const std::string url = cfg_.rest_base + std::string(path);
  std::vector<std::string> headers = {
      "CB-ACCESS-KEY: " + api_key_,
      "CB-ACCESS-SIGN: " + sig,
      "CB-ACCESS-TIMESTAMP: " + ts,
      "CB-ACCESS-PASSPHRASE: " + api_passphrase_,
      "Content-Type: application/json",
  };
  auto res = net::http_request(method, url, headers, body, 15);
  response_body = res.body;
  status = res.status;
  return res.ok();
}

std::string CoinbaseDerivAdapter::resolve_symbol(SymbolId id) const {
  auto it = symbol_names_.find(id);
  return it == symbol_names_.end() ? std::string{} : it->second;
}

void CoinbaseDerivAdapter::emit_reject(OrderId cid, const std::string& reason) {
  if (!om_) return;
  OrderRejectEvent rej;
  rej.client_order_id = cid;
  std::snprintf(rej.reason, sizeof(rej.reason), "%s", reason.c_str());
  rej.ts_ns = now_ns_steady();
  om_->on_reject(rej);
}

void CoinbaseDerivAdapter::emit_ack(OrderId cid, const std::string& eid) {
  if (!om_) return;
  OrderAckEvent ack;
  ack.client_order_id = cid;
  // map string uuid to numeric hash for internal id
  ack.exchange_order_id = static_cast<OrderId>(std::hash<std::string>{}(eid));
  ack.status = OrderStatus::New;
  ack.ts_ns = now_ns_steady();
  om_->on_ack(ack);
}

bool CoinbaseDerivAdapter::place_order(const OrderRequest& req) {
  if (!connected_.load()) return false;
  const auto product = resolve_symbol(req.symbol);
  if (product.empty()) {
    emit_reject(req.client_order_id, "unknown product");
    return false;
  }

  std::ostringstream json;
  json << "{";
  json << "\"product_id\":\"" << product << "\",";
  json << "\"side\":\"" << (req.side == Side::Buy ? "buy" : "sell") << "\",";
  json << "\"size\":\"" << qty_to_double(req.qty) << "\",";
  if (req.type == OrderType::Market) {
    json << "\"type\":\"market\"";
  } else {
    json << "\"type\":\"limit\",";
    json << "\"price\":\"" << price_to_double(req.price) << "\",";
    json << "\"time_in_force\":\"";
    if (req.type == OrderType::IOC || req.tif == TimeInForce::IOC) json << "IOC";
    else if (req.type == OrderType::FOK || req.tif == TimeInForce::FOK) json << "FOK";
    else json << "GTC";
    json << "\"";
    if (req.post_only || req.type == OrderType::PostOnly) json << ",\"post_only\":true";
  }
  json << ",\"client_oid\":\"" << req.client_order_id << "\"";
  json << "}";

  std::string body;
  int status = 0;
  const bool ok = private_request("POST", "/orders", json.str(), body, status);
  HFT_LOG_INFO("Coinbase", "place %s %s status=%d body=%.200s",
               to_string(req.side), product.c_str(), status, body.c_str());
  if (!ok) {
    auto msg = net::json_string_field(body, "message");
    if (msg.empty()) msg = body.substr(0, 80);
    emit_reject(req.client_order_id, msg);
    return false;
  }
  emit_ack(req.client_order_id, net::json_string_field(body, "id"));
  return true;
}

bool CoinbaseDerivAdapter::cancel_order(OrderId client_id, OrderId exchange_id) {
  // Coinbase cancels by order id UUID — we only have hashed id; try client
  (void)exchange_id;
  std::string body;
  int status = 0;
  // Without stored UUID map, cancel-all product is safer for demo
  if (symbol_names_.empty()) return false;
  const auto path = "/orders/client:" + std::to_string(client_id);
  const bool ok = private_request("DELETE", path, "", body, status);
  HFT_LOG_INFO("Coinbase", "cancel cid=%llu status=%d",
               static_cast<unsigned long long>(client_id), status);
  if (ok && om_) {
    OrderCancelAckEvent c;
    c.client_order_id = client_id;
    c.ts_ns = now_ns_steady();
    om_->on_cancel_ack(c);
  }
  return ok;
}

bool CoinbaseDerivAdapter::replace_order(OrderId client_id, const OrderRequest& new_req) {
  cancel_order(client_id, 0);
  return place_order(new_req);
}

// ---------------------------------------------------------------------------
// CoinDCX stub
// ---------------------------------------------------------------------------
bool CoinDCXDerivAdapter::connect() {
  HFT_LOG_ERROR("CoinDCX",
                "not supported in this project — use a CoinDCX-specific repo. "
                "This adapter refuses live trading.");
  connected_ = false;
  return false;
}

// ---------------------------------------------------------------------------
// Factory
// ---------------------------------------------------------------------------
std::unique_ptr<IExchangeAdapter> make_exchange(ExchangeId id) {
  switch (id) {
    case ExchangeId::BinanceFutures:
      return std::make_unique<BinanceFuturesAdapter>();
    case ExchangeId::CoinbaseDeriv:
      return std::make_unique<CoinbaseDerivAdapter>();
    case ExchangeId::CoinDCXDeriv:
      return std::make_unique<CoinDCXDerivAdapter>();
    case ExchangeId::Simulator:
    default:
      return std::make_unique<SimulatorExchange>();
  }
}

std::unique_ptr<IExchangeAdapter> make_exchange(const ExchangeConfig& cfg) {
  ExchangeConfig c = cfg;
  apply_exchange_defaults(c, true);
  auto ex = make_exchange(c.id);
  if (ex) ex->configure(c);
  return ex;
}

}  // namespace hft
