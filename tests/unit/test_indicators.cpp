#include "hft/market_data/indicators.hpp"
#include <cmath>

int test_indicators() {
  hft::indicators::SMA sma(3);
  sma.update(1);
  sma.update(2);
  sma.update(3);
  if (!sma.ready()) return 1;
  if (std::abs(sma.value() - 2.0) > 1e-9) return 2;

  hft::indicators::EMA ema(3);
  for (int i = 0; i < 10; ++i) ema.update(1.0);
  if (std::abs(ema.value() - 1.0) > 1e-6) return 3;

  hft::indicators::VWAP v(10);
  v.update(100, 1);
  v.update(200, 1);
  if (std::abs(v.value() - 150.0) > 1e-9) return 4;

  const double mp = hft::indicators::microprice(100, 101, 2, 1);
  // (101*2 + 100*1)/3 = 302/3
  if (std::abs(mp - 302.0 / 3.0) > 1e-9) return 5;

  hft::indicators::RSI rsi(5);
  for (int i = 0; i < 20; ++i) rsi.update(100.0 + i);
  if (!rsi.ready()) return 6;

  hft::indicators::OrderFlowDelta of;
  of.on_trade(hft::Side::Buy, 10);
  of.on_trade(hft::Side::Sell, 3);
  if (std::abs(of.delta() - 7.0) > 1e-9) return 7;
  if (std::abs(of.cvd() - 7.0) > 1e-9) return 8;

  return 0;
}
