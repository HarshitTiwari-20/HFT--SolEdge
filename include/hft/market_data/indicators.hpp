#pragma once

#include "hft/core/types.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace hft::indicators {

/// Simple Moving Average
class SMA {
public:
  explicit SMA(std::size_t period) : period_(period) {}

  void update(double x) {
    buf_.push_back(x);
    sum_ += x;
    if (buf_.size() > period_) {
      sum_ -= buf_.front();
      buf_.pop_front();
    }
  }

  [[nodiscard]] bool ready() const { return buf_.size() >= period_; }
  [[nodiscard]] double value() const {
    return buf_.empty() ? 0.0 : sum_ / static_cast<double>(buf_.size());
  }
  void reset() { buf_.clear(); sum_ = 0; }

private:
  std::size_t period_;
  std::deque<double> buf_;
  double sum_{0};
};

/// Exponential Moving Average
class EMA {
public:
  explicit EMA(std::size_t period)
      : period_(period),
        alpha_(2.0 / (static_cast<double>(period) + 1.0)) {}

  void update(double x) {
    if (!init_) {
      value_ = x;
      init_ = true;
      n_ = 1;
      return;
    }
    value_ = alpha_ * x + (1.0 - alpha_) * value_;
    ++n_;
  }

  [[nodiscard]] bool ready() const { return n_ >= period_; }
  [[nodiscard]] double value() const { return value_; }
  void reset() { init_ = false; n_ = 0; value_ = 0; }

private:
  std::size_t period_;
  double alpha_;
  double value_{0};
  bool init_{false};
  std::size_t n_{0};
};

/// Volume-Weighted Average Price (rolling window by samples)
class VWAP {
public:
  explicit VWAP(std::size_t window) : window_(window) {}

  void update(double price, double qty) {
    samples_.push_back({price, qty});
    num_ += price * qty;
    den_ += qty;
    if (samples_.size() > window_) {
      const auto& old = samples_.front();
      num_ -= old.price * old.qty;
      den_ -= old.qty;
      samples_.pop_front();
    }
  }

  [[nodiscard]] bool ready() const { return !samples_.empty() && den_ > 0; }
  [[nodiscard]] double value() const { return den_ > 0 ? num_ / den_ : 0.0; }
  void reset() { samples_.clear(); num_ = den_ = 0; }

private:
  struct Sample { double price; double qty; };
  std::size_t window_;
  std::deque<Sample> samples_;
  double num_{0};
  double den_{0};
};

/// Average True Range
class ATR {
public:
  explicit ATR(std::size_t period) : period_(period), ema_(period) {}

  void update(double high, double low, double close) {
    double tr = high - low;
    if (has_prev_) {
      tr = std::max(tr, std::abs(high - prev_close_));
      tr = std::max(tr, std::abs(low - prev_close_));
    }
    prev_close_ = close;
    has_prev_ = true;
    ema_.update(tr);
  }

  [[nodiscard]] bool ready() const { return ema_.ready(); }
  [[nodiscard]] double value() const { return ema_.value(); }

private:
  std::size_t period_;
  EMA ema_;
  double prev_close_{0};
  bool has_prev_{false};
};

/// Relative Strength Index
class RSI {
public:
  explicit RSI(std::size_t period = 14) : period_(period), avg_gain_(period), avg_loss_(period) {}

  void update(double close) {
    if (!has_prev_) {
      prev_ = close;
      has_prev_ = true;
      return;
    }
    const double ch = close - prev_;
    prev_ = close;
    avg_gain_.update(ch > 0 ? ch : 0.0);
    avg_loss_.update(ch < 0 ? -ch : 0.0);
  }

  [[nodiscard]] bool ready() const { return avg_gain_.ready() && avg_loss_.ready(); }
  [[nodiscard]] double value() const {
    const double loss = avg_loss_.value();
    if (loss <= 1e-12) return 100.0;
    const double rs = avg_gain_.value() / loss;
    return 100.0 - (100.0 / (1.0 + rs));
  }

private:
  std::size_t period_;
  EMA avg_gain_;
  EMA avg_loss_;
  double prev_{0};
  bool has_prev_{false};
};

/// MACD (12, 26, 9) default
class MACD {
public:
  MACD(std::size_t fast = 12, std::size_t slow = 26, std::size_t signal = 9)
      : fast_(fast), slow_(slow), signal_(signal) {}

  void update(double x) {
    fast_.update(x);
    slow_.update(x);
    if (fast_.ready() && slow_.ready()) {
      macd_ = fast_.value() - slow_.value();
      signal_.update(macd_);
    }
  }

  [[nodiscard]] bool ready() const { return signal_.ready(); }
  [[nodiscard]] double macd() const { return macd_; }
  [[nodiscard]] double signal() const { return signal_.value(); }
  [[nodiscard]] double hist() const { return macd_ - signal_.value(); }

private:
  EMA fast_;
  EMA slow_;
  EMA signal_;
  double macd_{0};
};

/// Bollinger Bands
class BollingerBands {
public:
  explicit BollingerBands(std::size_t period = 20, double mult = 2.0)
      : period_(period), mult_(mult) {}

  void update(double x) {
    buf_.push_back(x);
    if (buf_.size() > period_) buf_.pop_front();
  }

  [[nodiscard]] bool ready() const { return buf_.size() >= period_; }

  [[nodiscard]] double mid() const {
    double s = 0;
    for (double v : buf_) s += v;
    return buf_.empty() ? 0 : s / static_cast<double>(buf_.size());
  }

  [[nodiscard]] double stddev() const {
    if (buf_.size() < 2) return 0;
    const double m = mid();
    double var = 0;
    for (double v : buf_) {
      const double d = v - m;
      var += d * d;
    }
    return std::sqrt(var / static_cast<double>(buf_.size()));
  }

  [[nodiscard]] double upper() const { return mid() + mult_ * stddev(); }
  [[nodiscard]] double lower() const { return mid() - mult_ * stddev(); }

private:
  std::size_t period_;
  double mult_;
  std::deque<double> buf_;
};

/// Donchian Channels
class Donchian {
public:
  explicit Donchian(std::size_t period = 20) : period_(period) {}

  void update(double high, double low) {
    highs_.push_back(high);
    lows_.push_back(low);
    if (highs_.size() > period_) highs_.pop_front();
    if (lows_.size() > period_) lows_.pop_front();
  }

  [[nodiscard]] bool ready() const { return highs_.size() >= period_; }
  [[nodiscard]] double upper() const {
    return *std::max_element(highs_.begin(), highs_.end());
  }
  [[nodiscard]] double lower() const {
    return *std::min_element(lows_.begin(), lows_.end());
  }
  [[nodiscard]] double mid() const { return 0.5 * (upper() + lower()); }

private:
  std::size_t period_;
  std::deque<double> highs_;
  std::deque<double> lows_;
};

/// Average Directional Index (simplified Wilder)
class ADX {
public:
  explicit ADX(std::size_t period = 14) : period_(period), adx_ema_(period) {}

  void update(double high, double low, double close) {
    if (!has_prev_) {
      prev_high_ = high;
      prev_low_ = low;
      prev_close_ = close;
      has_prev_ = true;
      return;
    }
    const double up = high - prev_high_;
    const double down = prev_low_ - low;
    double plus_dm = (up > down && up > 0) ? up : 0;
    double minus_dm = (down > up && down > 0) ? down : 0;

    double tr = std::max({high - low, std::abs(high - prev_close_), std::abs(low - prev_close_)});
    prev_high_ = high;
    prev_low_ = low;
    prev_close_ = close;

    tr_sum_ = (tr_sum_ * (period_ - 1) + tr) / static_cast<double>(period_);
    plus_sum_ = (plus_sum_ * (period_ - 1) + plus_dm) / static_cast<double>(period_);
    minus_sum_ = (minus_sum_ * (period_ - 1) + minus_dm) / static_cast<double>(period_);

    if (tr_sum_ <= 1e-12) return;
    const double pdi = 100.0 * plus_sum_ / tr_sum_;
    const double mdi = 100.0 * minus_sum_ / tr_sum_;
    const double den = pdi + mdi;
    const double dx = den > 1e-12 ? 100.0 * std::abs(pdi - mdi) / den : 0;
    adx_ema_.update(dx);
    plus_di_ = pdi;
    minus_di_ = mdi;
    ++n_;
  }

  [[nodiscard]] bool ready() const { return n_ >= period_ && adx_ema_.ready(); }
  [[nodiscard]] double value() const { return adx_ema_.value(); }
  [[nodiscard]] double plus_di() const { return plus_di_; }
  [[nodiscard]] double minus_di() const { return minus_di_; }

private:
  std::size_t period_;
  EMA adx_ema_;
  double prev_high_{0}, prev_low_{0}, prev_close_{0};
  double tr_sum_{0}, plus_sum_{0}, minus_sum_{0};
  double plus_di_{0}, minus_di_{0};
  bool has_prev_{false};
  std::size_t n_{0};
};

/// Order-flow delta and CVD
class OrderFlowDelta {
public:
  void on_trade(Side aggressor, double qty) {
    if (aggressor == Side::Buy) {
      buy_vol_ += qty;
      delta_ += qty;
    } else {
      sell_vol_ += qty;
      delta_ -= qty;
    }
    cvd_ += (aggressor == Side::Buy) ? qty : -qty;
  }

  [[nodiscard]] double delta() const { return delta_; }
  [[nodiscard]] double cvd() const { return cvd_; }
  [[nodiscard]] double buy_vol() const { return buy_vol_; }
  [[nodiscard]] double sell_vol() const { return sell_vol_; }

  void reset_delta() { delta_ = 0; buy_vol_ = 0; sell_vol_ = 0; }
  void reset_all() { reset_delta(); cvd_ = 0; }

private:
  double buy_vol_{0};
  double sell_vol_{0};
  double delta_{0};
  double cvd_{0};
};

/// Realized volatility (std of log returns, annualization optional)
class RealizedVolatility {
public:
  explicit RealizedVolatility(std::size_t window) : window_(window) {}

  void update(double price) {
    if (price <= 0) return;
    if (has_prev_) {
      const double r = std::log(price / prev_);
      rets_.push_back(r);
      if (rets_.size() > window_) rets_.pop_front();
    }
    prev_ = price;
    has_prev_ = true;
  }

  [[nodiscard]] bool ready() const { return rets_.size() >= window_; }
  [[nodiscard]] double value() const {
    if (rets_.size() < 2) return 0;
    double mean = 0;
    for (double r : rets_) mean += r;
    mean /= static_cast<double>(rets_.size());
    double var = 0;
    for (double r : rets_) {
      const double d = r - mean;
      var += d * d;
    }
    var /= static_cast<double>(rets_.size() - 1);
    return std::sqrt(var);
  }

private:
  std::size_t window_;
  std::deque<double> rets_;
  double prev_{0};
  bool has_prev_{false};
};

/// Microprice from BBO
[[nodiscard]] inline double microprice(double bid, double ask, double bid_qty, double ask_qty) {
  const double den = bid_qty + ask_qty;
  if (den <= 0) return 0.5 * (bid + ask);
  return (ask * bid_qty + bid * ask_qty) / den;
}

/// Z-score helper
class ZScore {
public:
  explicit ZScore(std::size_t window) : window_(window) {}

  void update(double x) {
    buf_.push_back(x);
    if (buf_.size() > window_) buf_.pop_front();
  }

  [[nodiscard]] bool ready() const { return buf_.size() >= window_; }
  [[nodiscard]] double mean() const {
    double s = 0;
    for (double v : buf_) s += v;
    return buf_.empty() ? 0 : s / static_cast<double>(buf_.size());
  }
  [[nodiscard]] double stddev() const {
    if (buf_.size() < 2) return 0;
    const double m = mean();
    double var = 0;
    for (double v : buf_) {
      const double d = v - m;
      var += d * d;
    }
    return std::sqrt(var / static_cast<double>(buf_.size() - 1));
  }
  [[nodiscard]] double z(double x) const {
    const double s = stddev();
    if (s <= 1e-12) return 0;
    return (x - mean()) / s;
  }
  [[nodiscard]] double z_last() const {
    if (buf_.empty()) return 0;
    return z(buf_.back());
  }

private:
  std::size_t window_;
  std::deque<double> buf_;
};

}  // namespace hft::indicators
