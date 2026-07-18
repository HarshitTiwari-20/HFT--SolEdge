#pragma once

#include "hft/core/config.hpp"

#include <string>

namespace hft {

/// Canonical venue endpoints. Applied when config leaves URLs empty or
/// when `apply_exchange_defaults()` is called.
struct VenueEndpoints {
  std::string rest_base;
  std::string ws_base;
  std::string description;
};

[[nodiscard]] inline VenueEndpoints binance_futures_endpoints(bool testnet) {
  if (testnet) {
    return {
        "https://testnet.binancefuture.com",
        "wss://stream.binancefuture.com",
        "Binance USD-M Futures TESTNET",
    };
  }
  return {
      "https://fapi.binance.com",
      "wss://fstream.binance.com",
      "Binance USD-M Futures MAINNET",
  };
}

/// Coinbase Exchange (pro) style — HMAC key/secret/passphrase.
/// Sandbox for practice; production for real funds.
[[nodiscard]] inline VenueEndpoints coinbase_exchange_endpoints(bool sandbox) {
  if (sandbox) {
    return {
        "https://api-public.sandbox.exchange.coinbase.com",
        "wss://ws-feed-public.sandbox.exchange.coinbase.com",
        "Coinbase Exchange SANDBOX",
    };
  }
  return {
      "https://api.exchange.coinbase.com",
      "wss://ws-feed.exchange.coinbase.com",
      "Coinbase Exchange MAINNET",
  };
}

/// Fill rest_base / ws_base from venue defaults.
/// If force=true, always overwrite with canonical URLs for testnet/mainnet.
inline void apply_exchange_defaults(ExchangeConfig& cfg, bool force = false) {
  if (cfg.id == ExchangeId::BinanceFutures ||
      cfg.name.find("binance") != std::string::npos) {
    cfg.id = ExchangeId::BinanceFutures;
    auto ep = binance_futures_endpoints(cfg.testnet);
    if (force || cfg.rest_base.empty()) {
      cfg.rest_base = ep.rest_base;
      cfg.ws_base = ep.ws_base;
    }
    cfg.name = cfg.testnet ? "binance_futures_testnet" : "binance_futures_mainnet";
    return;
  }

  if (cfg.id == ExchangeId::CoinbaseDeriv ||
      cfg.name.find("coinbase") != std::string::npos) {
    cfg.id = ExchangeId::CoinbaseDeriv;
    auto ep = coinbase_exchange_endpoints(cfg.testnet);  // testnet ⇒ sandbox
    if (force || cfg.rest_base.empty()) {
      cfg.rest_base = ep.rest_base;
      cfg.ws_base = ep.ws_base;
    }
    cfg.name = cfg.testnet ? "coinbase_sandbox" : "coinbase_mainnet";
    return;
  }

  if (cfg.name.find("coindcx") != std::string::npos) {
    cfg.id = ExchangeId::CoinDCXDeriv;
    if (force || cfg.rest_base.empty()) {
      cfg.rest_base = "https://api.coindcx.com";
      cfg.ws_base = "wss://stream.coindcx.com";
    }
  }
}

[[nodiscard]] inline std::string mode_label(const AppConfig& cfg) {
  std::string mode = cfg.engine.paper_trading ? "PAPER (simulator)" : "REAL (live exchange)";
  std::string venue;
  switch (cfg.exchange.id) {
    case ExchangeId::BinanceFutures:
      venue = cfg.exchange.testnet ? "Binance Futures TESTNET" : "Binance Futures MAINNET";
      break;
    case ExchangeId::CoinbaseDeriv:
      venue = cfg.exchange.testnet ? "Coinbase SANDBOX" : "Coinbase MAINNET";
      break;
    case ExchangeId::CoinDCXDeriv:
      venue = "CoinDCX (not supported in this repo)";
      break;
    default:
      venue = "Simulator";
      break;
  }
  return mode + " | " + venue;
}

}  // namespace hft
