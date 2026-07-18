#pragma once

#include "hft/core/types.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <vector>

namespace hft {

struct LatencyStats {
  double mean_us{0};
  double p50_us{0};
  double p99_us{0};
  double max_us{0};
  std::uint64_t count{0};
};

class PerformanceTracker {
public:
  void on_trade_pnl(double pnl, double fee) {
    pnls_.push_back(pnl);
    fees_ += fee;
    if (pnl > 0) {
      gross_profit_ += pnl;
      ++wins_;
    } else if (pnl < 0) {
      gross_loss_ += -pnl;
      ++losses_;
    }
    equity_ += pnl - fee;
    if (equity_ > peak_) peak_ = equity_;
    const double dd = peak_ - equity_;
    if (dd > max_dd_) max_dd_ = dd;
    equity_curve_.push_back(equity_);
  }

  void on_latency_ns(std::int64_t ns) { latencies_.push_back(ns); }

  void on_inventory(double inv_abs) {
    inv_samples_.push_back(inv_abs);
  }

  [[nodiscard]] double sharpe(double periods_per_year = 365.0 * 24 * 60) const {
    if (pnls_.size() < 2) return 0;
    double mean = 0;
    for (double x : pnls_) mean += x;
    mean /= static_cast<double>(pnls_.size());
    double var = 0;
    for (double x : pnls_) {
      const double d = x - mean;
      var += d * d;
    }
    var /= static_cast<double>(pnls_.size() - 1);
    const double sd = std::sqrt(var);
    if (sd < 1e-12) return 0;
    return (mean / sd) * std::sqrt(periods_per_year / static_cast<double>(pnls_.size()));
  }

  [[nodiscard]] double sortino(double periods_per_year = 365.0 * 24 * 60) const {
    if (pnls_.size() < 2) return 0;
    double mean = 0;
    for (double x : pnls_) mean += x;
    mean /= static_cast<double>(pnls_.size());
    double downside = 0;
    int n = 0;
    for (double x : pnls_) {
      if (x < 0) {
        downside += x * x;
        ++n;
      }
    }
    if (n == 0) return mean > 0 ? 10.0 : 0;
    const double dsd = std::sqrt(downside / n);
    if (dsd < 1e-12) return 0;
    return (mean / dsd) * std::sqrt(periods_per_year / static_cast<double>(pnls_.size()));
  }

  [[nodiscard]] double profit_factor() const {
    if (gross_loss_ < 1e-12) return gross_profit_ > 0 ? 99.0 : 0;
    return gross_profit_ / gross_loss_;
  }

  [[nodiscard]] double win_rate() const {
    const auto t = wins_ + losses_;
    return t ? static_cast<double>(wins_) / static_cast<double>(t) : 0;
  }

  [[nodiscard]] double max_drawdown() const { return max_dd_; }
  [[nodiscard]] double avg_trade() const {
    return pnls_.empty() ? 0
                         : std::accumulate(pnls_.begin(), pnls_.end(), 0.0) /
                               static_cast<double>(pnls_.size());
  }

  [[nodiscard]] double expectancy() const {
    const double wr = win_rate();
    double avg_win = 0, avg_loss = 0;
    int nw = 0, nl = 0;
    for (double x : pnls_) {
      if (x > 0) {
        avg_win += x;
        ++nw;
      } else if (x < 0) {
        avg_loss += -x;
        ++nl;
      }
    }
    if (nw) avg_win /= nw;
    if (nl) avg_loss /= nl;
    return wr * avg_win - (1.0 - wr) * avg_loss;
  }

  [[nodiscard]] double inventory_risk() const {
    if (inv_samples_.empty()) return 0;
    double s = 0;
    for (double x : inv_samples_) s += x * x;
    return std::sqrt(s / static_cast<double>(inv_samples_.size()));
  }

  [[nodiscard]] LatencyStats latency_stats() const {
    LatencyStats st;
    if (latencies_.empty()) return st;
    std::vector<std::int64_t> v = latencies_;
    std::sort(v.begin(), v.end());
    st.count = v.size();
    double sum = 0;
    for (auto x : v) sum += static_cast<double>(x);
    st.mean_us = (sum / static_cast<double>(v.size())) / 1000.0;
    st.p50_us = static_cast<double>(v[v.size() / 2]) / 1000.0;
    st.p99_us = static_cast<double>(v[static_cast<std::size_t>(0.99 * (v.size() - 1))]) / 1000.0;
    st.max_us = static_cast<double>(v.back()) / 1000.0;
    return st;
  }

  [[nodiscard]] double equity() const { return equity_; }
  [[nodiscard]] double fees() const { return fees_; }
  [[nodiscard]] std::uint64_t num_trades() const { return pnls_.size(); }
  [[nodiscard]] const std::vector<double>& equity_curve() const { return equity_curve_; }

  void reset() {
    pnls_.clear();
    latencies_.clear();
    inv_samples_.clear();
    equity_curve_.clear();
    fees_ = equity_ = peak_ = max_dd_ = 0;
    gross_profit_ = gross_loss_ = 0;
    wins_ = losses_ = 0;
  }

private:
  std::vector<double> pnls_;
  std::vector<std::int64_t> latencies_;
  std::vector<double> inv_samples_;
  std::vector<double> equity_curve_;
  double fees_{0};
  double equity_{0};
  double peak_{0};
  double max_dd_{0};
  double gross_profit_{0};
  double gross_loss_{0};
  std::uint64_t wins_{0};
  std::uint64_t losses_{0};
};

}  // namespace hft
