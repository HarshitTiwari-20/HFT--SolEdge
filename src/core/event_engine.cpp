#include "hft/core/event_engine.hpp"
#include "hft/core/logger.hpp"

#include <algorithm>
#include <pthread.h>
#include <sched.h>

namespace hft {

EventEngine::EventEngine() = default;

EventEngine::~EventEngine() {
  stop();
}

void EventEngine::register_handler(IEventHandler* handler) {
  if (!handler) return;
  if (std::find(handlers_.begin(), handlers_.end(), handler) == handlers_.end()) {
    handlers_.push_back(handler);
  }
}

void EventEngine::unregister_handler(IEventHandler* handler) {
  handlers_.erase(std::remove(handlers_.begin(), handlers_.end(), handler), handlers_.end());
}

bool EventEngine::publish(const Event& event) noexcept {
  if (!queue_.try_push(event)) {
    dropped_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  return true;
}

bool EventEngine::publish(Event&& event) noexcept {
  if (!queue_.try_push(std::move(event))) {
    dropped_.fetch_add(1, std::memory_order_relaxed);
    return false;
  }
  return true;
}

void EventEngine::start() {
  if (running_.exchange(true)) return;
  stop_requested_.store(false);
  thread_ = std::thread([this] { run_loop(); });
}

void EventEngine::stop() {
  if (!running_.load()) return;
  stop_requested_.store(true);
  if (thread_.joinable()) thread_.join();
  running_.store(false);
}

std::size_t EventEngine::poll(std::size_t max_events) {
  std::size_t n = 0;
  Event ev;
  while (n < max_events && queue_.try_pop(ev)) {
    dispatch(ev);
    ++n;
  }
  return n;
}

std::size_t EventEngine::spin_once(std::size_t max_events) {
  return poll(max_events);
}

void EventEngine::run_loop() {
  apply_affinity();
  HFT_LOG_INFO("EventEngine", "dispatch thread started (busy_poll=%d)", busy_poll_ ? 1 : 0);

  Event ev;
  while (!stop_requested_.load(std::memory_order_acquire)) {
    std::size_t batch = 0;
    while (batch < 256 && queue_.try_pop(ev)) {
      dispatch(ev);
      ++batch;
    }
    if (batch == 0) {
      if (!busy_poll_) {
        std::this_thread::sleep_for(std::chrono::microseconds(50));
      } else {
        // Pause hint to reduce power / HT contention while spinning
#if defined(__x86_64__) || defined(_M_X64)
        __builtin_ia32_pause();
#else
        std::this_thread::yield();
#endif
      }
    }
  }

  // Drain remaining
  while (queue_.try_pop(ev)) {
    dispatch(ev);
  }
  HFT_LOG_INFO("EventEngine", "dispatch thread stopped processed=%llu dropped=%llu",
               static_cast<unsigned long long>(processed_.load()),
               static_cast<unsigned long long>(dropped_.load()));
}

void EventEngine::dispatch(const Event& event) {
  processed_.fetch_add(1, std::memory_order_relaxed);
  for (auto* h : handlers_) {
    h->on_event(event);
  }
}

void EventEngine::apply_affinity() {
  if (cpu_affinity_ < 0) return;
#if defined(__linux__)
  cpu_set_t set;
  CPU_ZERO(&set);
  CPU_SET(cpu_affinity_, &set);
  if (pthread_setaffinity_np(pthread_self(), sizeof(set), &set) != 0) {
    HFT_LOG_WARN("EventEngine", "failed to set CPU affinity to %d", cpu_affinity_);
  } else {
    HFT_LOG_INFO("EventEngine", "pinned to CPU %d", cpu_affinity_);
  }
#else
  (void)cpu_affinity_;
#endif
}

}  // namespace hft
