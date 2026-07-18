add_library(hft_backtest_lib
  backtest_engine.cpp
)
target_include_directories(hft_backtest_lib PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_backtest_lib
  PUBLIC hft_strategy hft_exchange hft_risk hft_metrics hft_options hft_warnings
)
# Alias for readability
add_library(hft::backtest ALIAS hft_backtest_lib)
