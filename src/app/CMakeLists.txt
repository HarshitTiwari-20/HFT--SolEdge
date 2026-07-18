add_executable(hft_backtest main_backtest.cpp)
target_link_libraries(hft_backtest
  PRIVATE hft_backtest_lib hft_strategy hft_options hft_warnings
)

add_executable(hft_live main_live.cpp)
target_link_libraries(hft_live
  PRIVATE hft_strategy hft_exchange hft_risk hft_execution hft_market_data
          hft_core hft_net hft_utils hft_options hft_warnings Threads::Threads
)
