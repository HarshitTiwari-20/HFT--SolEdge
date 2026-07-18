add_library(hft_market_data
  order_book.cpp
  market_data_engine.cpp
)
target_include_directories(hft_market_data PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_market_data PUBLIC hft_core hft_options hft_warnings)
