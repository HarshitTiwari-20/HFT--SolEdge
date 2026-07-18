add_library(hft_exchange
  simulator_exchange.cpp
  binance_adapter.cpp
)
target_include_directories(hft_exchange PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_exchange
  PUBLIC hft_market_data hft_execution hft_core hft_net hft_options hft_warnings
  PRIVATE Threads::Threads
)
