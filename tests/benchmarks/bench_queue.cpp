#include "hft/memory/spsc_queue.hpp"

#include <chrono>
#include <cstdio>
#include <thread>

int main() {
  hft::memory::SpscQueue<std::uint64_t, 1 << 16> q;
  constexpr std::uint64_t N = 1'000'000;
  std::uint64_t sum = 0;

  const auto t0 = std::chrono::steady_clock::now();
  std::thread prod([&] {
    for (std::uint64_t i = 0; i < N;) {
      if (q.try_push(i)) ++i;
    }
  });
  std::thread cons([&] {
    std::uint64_t got = 0;
    std::uint64_t v = 0;
    while (got < N) {
      if (q.try_pop(v)) {
        sum += v;
        ++got;
      }
    }
  });
  prod.join();
  cons.join();
  const auto t1 = std::chrono::steady_clock::now();
  const double sec = std::chrono::duration<double>(t1 - t0).count();
  std::printf("spsc: %.2f Mops/sec sum=%llu\n", (N / sec) / 1e6,
              static_cast<unsigned long long>(sum));
  return 0;
}
