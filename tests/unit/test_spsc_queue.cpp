#include "hft/memory/spsc_queue.hpp"

int test_spsc_queue() {
  hft::memory::SpscQueue<int, 8> q;
  if (!q.empty()) return 1;
  if (!q.try_push(1)) return 2;
  if (!q.try_push(2)) return 3;
  int v = 0;
  if (!q.try_pop(v) || v != 1) return 4;
  if (!q.try_pop(v) || v != 2) return 5;
  if (q.try_pop(v)) return 6;

  // Fill to capacity-1
  for (int i = 0; i < 7; ++i) {
    if (!q.try_push(i)) return 10 + i;
  }
  if (q.try_push(99)) return 20;  // full
  return 0;
}
