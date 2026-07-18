add_executable(hft_unit_tests
  unit/test_order_book.cpp
  unit/test_spsc_queue.cpp
  unit/test_risk.cpp
  unit/test_indicators.cpp
  unit/test_position.cpp
  unit/test_main.cpp
)
target_link_libraries(hft_unit_tests
  PRIVATE hft_market_data hft_risk hft_execution hft_core hft_options hft_warnings
)
add_test(NAME unit COMMAND hft_unit_tests)

add_executable(hft_integration_tests
  integration/test_backtest_smoke.cpp
)
target_link_libraries(hft_integration_tests
  PRIVATE hft_backtest_lib hft_strategy hft_options hft_warnings
)
add_test(NAME integration COMMAND hft_integration_tests)

add_executable(hft_stress_tests
  stress/test_event_throughput.cpp
)
target_link_libraries(hft_stress_tests
  PRIVATE hft_core hft_options hft_warnings
)
add_test(NAME stress COMMAND hft_stress_tests)
