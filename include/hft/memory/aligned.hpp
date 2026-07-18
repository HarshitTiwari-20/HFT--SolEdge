#pragma once

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

namespace hft::memory {

inline constexpr std::size_t kCacheLineSize = 64;

template <typename T>
struct alignas(kCacheLineSize) CacheAligned {
  T value{};

  CacheAligned() = default;
  explicit CacheAligned(const T& v) : value(v) {}
  explicit CacheAligned(T&& v) : value(std::move(v)) {}

  T& get() noexcept { return value; }
  const T& get() const noexcept { return value; }

  operator T&() noexcept { return value; }
  operator const T&() const noexcept { return value; }
};

// Prevent false sharing between hot counters.
template <typename T>
using Padded = CacheAligned<T>;

template <typename T>
[[nodiscard]] constexpr std::size_t cache_line_pad() noexcept {
  constexpr auto sz = sizeof(T);
  if constexpr (sz % kCacheLineSize == 0) return 0;
  else return kCacheLineSize - (sz % kCacheLineSize);
}

// Over-aligned allocation helper (C++17+ new with alignment).
template <typename T, typename... Args>
[[nodiscard]] T* aligned_new(Args&&... args) {
  void* mem = ::operator new(sizeof(T), std::align_val_t{alignof(T)});
  try {
    return new (mem) T(std::forward<Args>(args)...);
  } catch (...) {
    ::operator delete(mem, std::align_val_t{alignof(T)});
    throw;
  }
}

template <typename T>
void aligned_delete(T* p) noexcept {
  if (!p) return;
  p->~T();
  ::operator delete(static_cast<void*>(p), std::align_val_t{alignof(T)});
}

}  // namespace hft::memory
