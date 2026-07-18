#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace hft {

enum class LogLevel : std::uint8_t {
  Trace = 0,
  Debug,
  Info,
  Warn,
  Error,
  Fatal
};

[[nodiscard]] constexpr const char* to_string(LogLevel l) noexcept {
  switch (l) {
    case LogLevel::Trace: return "TRACE";
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info:  return "INFO";
    case LogLevel::Warn:  return "WARN";
    case LogLevel::Error: return "ERROR";
    case LogLevel::Fatal: return "FATAL";
  }
  return "UNKNOWN";
}

/// Async structured logger with text + optional binary/CSV/JSON sinks.
/// Hot path: try_log is non-blocking (drops if queue full under extreme load).
class Logger {
public:
  struct Config {
    LogLevel min_level{LogLevel::Info};
    std::string text_path{"logs/hft.log"};
    std::string binary_path{"logs/hft.bin"};
    std::string csv_path{"logs/hft.csv"};
    std::string json_path{"logs/hft.jsonl"};
    bool enable_console{true};
    bool enable_text{true};
    bool enable_binary{false};
    bool enable_csv{false};
    bool enable_json{false};
    std::size_t queue_capacity{8192};
  };

  static Logger& instance();

  void init(const Config& cfg);
  void shutdown();

  void set_level(LogLevel level) noexcept {
    min_level_.store(static_cast<std::uint8_t>(level), std::memory_order_relaxed);
  }

  [[nodiscard]] LogLevel level() const noexcept {
    return static_cast<LogLevel>(min_level_.load(std::memory_order_relaxed));
  }

  void log(LogLevel level, std::string_view component, std::string_view message);

  template <typename... Args>
  void logf(LogLevel level, std::string_view component, const char* fmt, Args&&... args) {
    if (level < this->level()) return;
    char buf[1024];
    // snprintf is fine for logging path
    [[maybe_unused]] int n = std::snprintf(buf, sizeof(buf), fmt, std::forward<Args>(args)...);
    log(level, component, std::string_view(buf));
  }

private:
  Logger() = default;
  ~Logger();

  struct Entry {
    LogLevel level{LogLevel::Info};
    std::int64_t ts_ns{0};
    char component[32]{};
    char message[896]{};
  };

  void worker();
  void write_entry(const Entry& e);

  Config cfg_{};
  std::atomic<std::uint8_t> min_level_{static_cast<std::uint8_t>(LogLevel::Info)};
  std::atomic<bool> running_{false};
  std::thread worker_;

  std::mutex mu_;
  std::vector<Entry> queue_;
  std::size_t capacity_{8192};

  std::ofstream text_out_;
  std::ofstream bin_out_;
  std::ofstream csv_out_;
  std::ofstream json_out_;
};

// Convenience macros
#define HFT_LOG_TRACE(comp, ...) ::hft::Logger::instance().logf(::hft::LogLevel::Trace, comp, __VA_ARGS__)
#define HFT_LOG_DEBUG(comp, ...) ::hft::Logger::instance().logf(::hft::LogLevel::Debug, comp, __VA_ARGS__)
#define HFT_LOG_INFO(comp, ...)  ::hft::Logger::instance().logf(::hft::LogLevel::Info,  comp, __VA_ARGS__)
#define HFT_LOG_WARN(comp, ...)  ::hft::Logger::instance().logf(::hft::LogLevel::Warn,  comp, __VA_ARGS__)
#define HFT_LOG_ERROR(comp, ...) ::hft::Logger::instance().logf(::hft::LogLevel::Error, comp, __VA_ARGS__)
#define HFT_LOG_FATAL(comp, ...) ::hft::Logger::instance().logf(::hft::LogLevel::Fatal, comp, __VA_ARGS__)

}  // namespace hft
