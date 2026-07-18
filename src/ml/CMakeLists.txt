add_library(hft_ml INTERFACE)
target_include_directories(hft_ml INTERFACE ${HFT_INCLUDE_DIR})
target_link_libraries(hft_ml INTERFACE hft_market_data hft_options hft_warnings)
