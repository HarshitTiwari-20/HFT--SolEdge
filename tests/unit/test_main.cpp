// Minimal test runner (no external framework dependency).
#include <cstdio>
#include <cstdlib>

extern int test_order_book();
extern int test_spsc_queue();
extern int test_risk();
extern int test_indicators();
extern int test_position();

#define RUN(name)                                                                                 \
  do {                                                                                            \
    std::printf("[ RUN  ] %s\n", #name);                                                          \
    int _r = name();                                                                              \
    if (_r != 0) {                                                                                \
      std::printf("[ FAIL ] %s (%d)\n", #name, _r);                                               \
      return _r;                                                                                  \
    }                                                                                             \
    std::printf("[  OK  ] %s\n", #name);                                                          \
  } while (0)

int main() {
  RUN(test_spsc_queue);
  RUN(test_order_book);
  RUN(test_indicators);
  RUN(test_position);
  RUN(test_risk);
  std::printf("All unit tests passed.\n");
  return 0;
}
