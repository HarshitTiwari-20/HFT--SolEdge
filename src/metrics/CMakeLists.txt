add_library(hft_metrics INTERFACE)
target_include_directories(hft_metrics INTERFACE ${HFT_INCLUDE_DIR})
target_link_libraries(hft_metrics INTERFACE hft_core hft_options hft_warnings)
