#include "hft/core/logger.hpp"
#include "hft/core/types.hpp"

#include <ctime>
#include <filesystem>
#include <iostream>

namespace hft {

Logger& Logger::instance() {
  static Logger inst;
  return inst;
}

Logger::~Logger() {
  shutdown();
}

void Logger::init(const Config& cfg) {
  shutdown();
  cfg_ = cfg;
  capacity_ = cfg.queue_capacity;
  min_level_.store(static_cast<std::uint8_t>(cfg.min_level), std::memory_order_relaxed);

  namespace fs = std::filesystem;
  auto ensure_parent = [](const std::string& path) {
    if (path.empty()) return;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path());
  };

  if (cfg.enable_text) {
    ensure_parent(cfg.text_path);
    text_out_.open(cfg.text_path, std::ios::app);
  }
  if (cfg.enable_binary) {
    ensure_parent(cfg.binary_path);
    bin_out_.open(cfg.binary_path, std::ios::app | std::ios::binary);
  }
  if (cfg.enable_csv) {
    ensure_parent(cfg.csv_path);
    const bool new_file = !fs::exists(cfg.csv_path) || fs::file_size(cfg.csv_path) == 0;
    csv_out_.open(cfg.csv_path, std::ios::app);
    if (new_file && csv_out_) {
      csv_out_ << "ts_ns,level,component,message\n";
    }
  }
  if (cfg.enable_json) {
    ensure_parent(cfg.json_path);
    json_out_.open(cfg.json_path, std::ios::app);
  }

  running_.store(true);
  worker_ = std::thread([this] { worker(); });
}

void Logger::shutdown() {
  if (!running_.exchange(false)) return;
  if (worker_.joinable()) worker_.join();
  text_out_.close();
  bin_out_.close();
  csv_out_.close();
  json_out_.close();
}

void Logger::log(LogLevel level, std::string_view component, std::string_view message) {
  if (level < this->level()) return;

  Entry e;
  e.level = level;
  e.ts_ns = now_ns_wall();
  const auto clen = std::min(component.size(), sizeof(e.component) - 1);
  std::memcpy(e.component, component.data(), clen);
  e.component[clen] = '\0';
  const auto mlen = std::min(message.size(), sizeof(e.message) - 1);
  std::memcpy(e.message, message.data(), mlen);
  e.message[mlen] = '\0';

  {
    std::lock_guard lock(mu_);
    if (queue_.size() >= capacity_) {
      // Drop oldest under pressure
      if (!queue_.empty()) queue_.erase(queue_.begin());
    }
    queue_.push_back(e);
  }
}

void Logger::worker() {
  std::vector<Entry> local;
  local.reserve(256);
  while (running_.load(std::memory_order_acquire) || true) {
    {
      std::lock_guard lock(mu_);
      local.swap(queue_);
    }
    if (local.empty()) {
      if (!running_.load(std::memory_order_acquire)) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
      continue;
    }
    for (const auto& e : local) write_entry(e);
    local.clear();
  }
}

void Logger::write_entry(const Entry& e) {
  const auto sec = e.ts_ns / 1'000'000'000LL;
  const auto nsec = e.ts_ns % 1'000'000'000LL;
  std::time_t t = static_cast<std::time_t>(sec);
  std::tm tm{};
  gmtime_r(&t, &tm);
  char tbuf[64];
  std::snprintf(tbuf, sizeof(tbuf), "%04d-%02d-%02dT%02d:%02d:%02d.%09lldZ",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                tm.tm_hour, tm.tm_min, tm.tm_sec,
                static_cast<long long>(nsec));

  char line[1200];
  std::snprintf(line, sizeof(line), "%s [%s] [%s] %s",
                tbuf, to_string(e.level), e.component, e.message);

  if (cfg_.enable_console) {
    std::FILE* out = (e.level >= LogLevel::Error) ? stderr : stdout;
    std::fputs(line, out);
    std::fputc('\n', out);
  }
  if (text_out_) {
    text_out_ << line << '\n';
    text_out_.flush();
  }
  if (csv_out_) {
    csv_out_ << e.ts_ns << ',' << to_string(e.level) << ',' << e.component << ",\""
             << e.message << "\"\n";
  }
  if (json_out_) {
    json_out_ << "{\"ts_ns\":" << e.ts_ns
              << ",\"level\":\"" << to_string(e.level)
              << "\",\"component\":\"" << e.component
              << "\",\"message\":\"" << e.message << "\"}\n";
  }
  if (bin_out_) {
    // Binary record: ts_ns | level | component[32] | message[896]
    bin_out_.write(reinterpret_cast<const char*>(&e.ts_ns), sizeof(e.ts_ns));
    const std::uint8_t lv = static_cast<std::uint8_t>(e.level);
    bin_out_.write(reinterpret_cast<const char*>(&lv), 1);
    bin_out_.write(e.component, 32);
    bin_out_.write(e.message, 896);
  }
}

}  // namespace hft
