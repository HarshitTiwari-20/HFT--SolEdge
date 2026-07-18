#include "hft/core/event_engine.hpp"
#include "hft/core/logger.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

struct CountingHandler : hft::IEventHandler {
  std::atomic<std::uint64_t> n{0};
  void on_event(const hft::Event&) override { n.fetch_add(1, std::memory_order_relaxed); }
};

int main() {
  hft::Logger::Config log_cfg;
  log_cfg.min_level = hft::LogLevel::Error;
  log_cfg.enable_console = false;
  log_cfg.enable_text = false;
  hft::Logger::instance().init(log_cfg);

  hft::EventEngine eng;
  eng.set_busy_poll(true);
  CountingHandler h;
  eng.register_handler(&h);
  eng.start();

  constexpr std::uint64_t N = 100000;
  const auto t0 = std::chrono::steady_clock::now();
  std::uint64_t sent = 0;
  while (sent < N) {
    hft::Event e = hft::Event::make(hft::EventType::Heartbeat);
    if (eng.publish(e)) ++sent;
  }
  // Wait for drain
  while (h.n.load() < N) {
    std::this_thread::sleep_for(std::chrono::microseconds(100));
  }
  const auto t1 = std::chrono::steady_clock::now();
  eng.stop();

  const double sec = std::chrono::duration<double>(t1 - t0).count();
  const double rate = static_cast<double>(N) / sec;
  std::printf("throughput: %.0f events/sec (%.3f sec for %llu)\n", rate, sec,
              static_cast<unsigned long long>(N));
  if (rate < 10'000) {
    std::printf("FAIL: throughput too low\n");
    return 1;
  }
  hft::Logger::instance().shutdown();
  return 0;
}
