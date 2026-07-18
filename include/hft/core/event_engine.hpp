#pragma once

#include "hft/core/event.hpp"
#include "hft/memory/spsc_queue.hpp"

#include <atomic>
#include <chrono>
#include <functional>
#include <thread>
#include <vector>

namespace hft {

/// Central event dispatcher.
/// Producers push into an SPSC (or multi-queue fan-in); the engine thread
/// drains and fans out to registered handlers.
///
/// For multi-producer scenarios, use `publish_mpsc` path (mutex-protected
/// overflow) or dedicate one queue per producer and poll them in order.
class EventEngine {
public:
  static constexpr std::size_t kQueueSize = 1 << 12;  // 4096 events (heap-backed)

  EventEngine();
  ~EventEngine();

  EventEngine(const EventEngine&) = delete;
  EventEngine& operator=(const EventEngine&) = delete;

  void register_handler(IEventHandler* handler);
  void unregister_handler(IEventHandler* handler);

  /// Non-blocking publish (returns false if queue full).
  [[nodiscard]] bool publish(const Event& event) noexcept;
  [[nodiscard]] bool publish(Event&& event) noexcept;

  /// Start/stop the dispatch thread.
  void start();
  void stop();

  /// Single-threaded poll (for backtest / deterministic mode).
  std::size_t poll(std::size_t max_events = 1024);

  /// Busy-spin drain until empty or max iterations (low-latency mode).
  std::size_t spin_once(std::size_t max_events = 64);

  [[nodiscard]] bool running() const noexcept {
    return running_.load(std::memory_order_acquire);
  }

  [[nodiscard]] std::uint64_t processed() const noexcept {
    return processed_.load(std::memory_order_relaxed);
  }
  [[nodiscard]] std::uint64_t dropped() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
  }

  /// Optional CPU affinity for the engine thread (-1 = no pin).
  void set_cpu_affinity(int cpu) { cpu_affinity_ = cpu; }

  /// Busy poll vs sleep-when-idle.
  void set_busy_poll(bool enabled) { busy_poll_ = enabled; }

private:
  void run_loop();
  void dispatch(const Event& event);
  void apply_affinity();

  memory::SpscQueue<Event, kQueueSize> queue_;
  std::vector<IEventHandler*> handlers_;
  std::atomic<bool> running_{false};
  std::atomic<bool> stop_requested_{false};
  std::thread thread_;
  std::atomic<std::uint64_t> processed_{0};
  std::atomic<std::uint64_t> dropped_{0};
  int cpu_affinity_{-1};
  bool busy_poll_{true};
};

}  // namespace hft
