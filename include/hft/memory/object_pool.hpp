#pragma once

#include "hft/memory/aligned.hpp"

#include <cassert>
#include <cstddef>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace hft::memory {

/// Fixed-capacity, preallocated object pool. Thread-unsafe by design;
/// pair with one pool per thread or protect externally.
template <typename T>
class ObjectPool {
public:
  explicit ObjectPool(std::size_t capacity)
      : capacity_(capacity),
        storage_(static_cast<std::byte*>(
            ::operator new(capacity * sizeof(T), std::align_val_t{alignof(T)}))) {
    free_list_.reserve(capacity);
    for (std::size_t i = 0; i < capacity; ++i) {
      free_list_.push_back(reinterpret_cast<T*>(storage_ + i * sizeof(T)));
    }
  }

  ObjectPool(const ObjectPool&) = delete;
  ObjectPool& operator=(const ObjectPool&) = delete;

  ~ObjectPool() {
    // Caller must free all live objects before destroy.
    ::operator delete(storage_, std::align_val_t{alignof(T)});
  }

  template <typename... Args>
  [[nodiscard]] T* acquire(Args&&... args) {
    if (free_list_.empty()) return nullptr;
    T* slot = free_list_.back();
    free_list_.pop_back();
    return new (slot) T(std::forward<Args>(args)...);
  }

  void release(T* obj) noexcept {
    if (!obj) return;
    obj->~T();
    free_list_.push_back(obj);
  }

  [[nodiscard]] std::size_t capacity() const noexcept { return capacity_; }
  [[nodiscard]] std::size_t available() const noexcept { return free_list_.size(); }
  [[nodiscard]] std::size_t in_use() const noexcept { return capacity_ - free_list_.size(); }

private:
  std::size_t capacity_;
  std::byte* storage_;
  std::vector<T*> free_list_;
};

/// Bump / arena allocator for ephemeral short-lived buffers (e.g. parse frames).
class Arena {
public:
  explicit Arena(std::size_t bytes)
      : size_(bytes),
        base_(static_cast<std::byte*>(::operator new(bytes, std::align_val_t{64}))),
        offset_(0) {}

  Arena(const Arena&) = delete;
  Arena& operator=(const Arena&) = delete;

  ~Arena() { ::operator delete(base_, std::align_val_t{64}); }

  [[nodiscard]] void* allocate(std::size_t n, std::size_t align = alignof(std::max_align_t)) {
    const auto aligned_off = (offset_ + (align - 1)) & ~(align - 1);
    if (aligned_off + n > size_) return nullptr;
    void* p = base_ + aligned_off;
    offset_ = aligned_off + n;
    return p;
  }

  template <typename T>
  [[nodiscard]] T* allocate_array(std::size_t count) {
    return static_cast<T*>(allocate(sizeof(T) * count, alignof(T)));
  }

  void reset() noexcept { offset_ = 0; }

  [[nodiscard]] std::size_t used() const noexcept { return offset_; }
  [[nodiscard]] std::size_t remaining() const noexcept { return size_ - offset_; }
  [[nodiscard]] std::size_t capacity() const noexcept { return size_; }

private:
  std::size_t size_;
  std::byte* base_;
  std::size_t offset_;
};

}  // namespace hft::memory
