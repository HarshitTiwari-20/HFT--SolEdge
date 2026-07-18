add_library(hft_strategy
  strategy_engine.cpp
  register_strategies.cpp
  strategies/market_making.cpp
  strategies/order_book_imbalance.cpp
  strategies/microprice_strategy.cpp
  strategies/momentum_ignition.cpp
  strategies/mean_reversion.cpp
  strategies/trend_following.cpp
  strategies/liquidity_detection.cpp
  strategies/stat_arb.cpp
  strategies/volume_profile.cpp
  strategies/order_flow.cpp
)
target_include_directories(hft_strategy PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_strategy
  PUBLIC hft_market_data hft_execution hft_core hft_options hft_warnings
)
