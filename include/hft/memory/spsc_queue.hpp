#pragma once

#include "hft/memory/aligned.hpp"

#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <optional>
#include <type_traits>
#include <utility>

namespace hft::memory {

/// Wait-free Single-Producer Single-Consumer ring buffer.
/// Capacity must be power of two. Storage is heap-allocated to avoid huge stack objects.
template <typename T, std::size_t Capacity>
class SpscQueue {
  static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0,
                "Capacity must be a power of two");

public:
  SpscQueue()
      : slots_(static_cast<T*>(::operator new[](sizeof(T) * Capacity,
                                                std::align_val_t{alignof(T)}))) {
    for (std::size_t i = 0; i < Capacity; ++i) {
      new (slots_ + i) T();
    }
  }

  SpscQueue(const SpscQueue&) = delete;
  SpscQueue& operator=(const SpscQueue&) = delete;

  ~SpscQueue() {
    if (!slots_) return;
    for (std::size_t i = 0; i < Capacity; ++i) {
      slots_[i].~T();
    }
    ::operator delete[](slots_, std::align_val_t{alignof(T)});
  }

  [[nodiscard]] bool try_push(const T& item) noexcept {
    const auto head = head_.load(std::memory_order_relaxed);
    const auto next = (head + 1) & mask_;
    if (next == tail_.load(std::memory_order_acquire)) {
      return false;  // full
    }
    slots_[head] = item;
    head_.store(next, std::memory_order_release);
    return true;
  }

  [[nodiscard]] bool try_push(T&& item) noexcept {
    const auto head = head_.load(std::memory_order_relaxed);
    const auto next = (head + 1) & mask_;
    if (next == tail_.load(std::memory_order_acquire)) {
      return false;
    }
    slots_[head] = std::move(item);
    head_.store(next, std::memory_order_release);
    return true;
  }

  [[nodiscard]] bool try_pop(T& out) noexcept {
    const auto tail = tail_.load(std::memory_order_relaxed);
    if (tail == head_.load(std::memory_order_acquire)) {
      return false;  // empty
    }
    out = std::move(slots_[tail]);
    tail_.store((tail + 1) & mask_, std::memory_order_release);
    return true;
  }

  [[nodiscard]] std::optional<T> try_pop() noexcept {
    T tmp;
    if (!try_pop(tmp)) return std::nullopt;
    return tmp;
  }

  [[nodiscard]] bool empty() const noexcept {
    return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
  }

  [[nodiscard]] std::size_t size_approx() const noexcept {
    const auto h = head_.load(std::memory_order_acquire);
    const auto t = tail_.load(std::memory_order_acquire);
    return (h - t) & mask_;
  }

  static constexpr std::size_t capacity() noexcept { return Capacity - 1; }

private:
  static constexpr std::size_t mask_ = Capacity - 1;

  alignas(kCacheLineSize) std::atomic<std::size_t> head_{0};
  alignas(kCacheLineSize) std::atomic<std::size_t> tail_{0};
  T* slots_{nullptr};
};

/// Multi-producer single-consumer queue (heap slots).
template <typename T, std::size_t Capacity>
class MpscQueue {
public:
  MpscQueue()
      : slots_(static_cast<T*>(::operator new[](sizeof(T) * Capacity,
                                                std::align_val_t{alignof(T)}))),
        seq_(static_cast<std::atomic<std::size_t>*>(
            ::operator new[](sizeof(std::atomic<std::size_t>) * Capacity,
                             std::align_val_t{alignof(std::atomic<std::size_t>)}))) {
    for (std::size_t i = 0; i < Capacity; ++i) {
      new (slots_ + i) T();
      new (seq_ + i) std::atomic<std::size_t>(0);
    }
  }

  MpscQueue(const MpscQueue&) = delete;
  MpscQueue& operator=(const MpscQueue&) = delete;

  ~MpscQueue() {
    if (slots_) {
      for (std::size_t i = 0; i < Capacity; ++i) slots_[i].~T();
      ::operator delete[](slots_, std::align_val_t{alignof(T)});
    }
    if (seq_) {
      for (std::size_t i = 0; i < Capacity; ++i) seq_[i].~atomic();
      ::operator delete[](seq_, std::align_val_t{alignof(std::atomic<std::size_t>)});
    }
  }

  [[nodiscard]] bool try_push(const T& item) noexcept {
    std::size_t expected = write_idx_.load(std::memory_order_relaxed);
    for (;;) {
      const auto next = (expected + 1) & mask_;
      if (next == read_idx_.load(std::memory_order_acquire)) return false;
      if (write_idx_.compare_exchange_weak(expected, next,
                                           std::memory_order_acq_rel,
                                           std::memory_order_relaxed)) {
        slots_[expected] = item;
        seq_[expected].store(expected + 1, std::memory_order_release);
        return true;
      }
    }
  }

  [[nodiscard]] bool try_pop(T& out) noexcept {
    const auto r = read_idx_.load(std::memory_order_relaxed);
    if (seq_[r].load(std::memory_order_acquire) != r + 1) return false;
    out = std::move(slots_[r]);
    seq_[r].store(0, std::memory_order_relaxed);
    read_idx_.store((r + 1) & mask_, std::memory_order_release);
    return true;
  }

  [[nodiscard]] bool empty() const noexcept {
    const auto r = read_idx_.load(std::memory_order_acquire);
    return seq_[r].load(std::memory_order_acquire) != r + 1;
  }

private:
  static constexpr std::size_t mask_ = Capacity - 1;
  static_assert(Capacity > 0 && (Capacity & (Capacity - 1)) == 0);

  alignas(kCacheLineSize) std::atomic<std::size_t> write_idx_{0};
  alignas(kCacheLineSize) std::atomic<std::size_t> read_idx_{0};
  T* slots_{nullptr};
  std::atomic<std::size_t>* seq_{nullptr};
};

}  // namespace hft::memory
