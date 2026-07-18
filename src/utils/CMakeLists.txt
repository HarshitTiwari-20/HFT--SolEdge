add_library(hft_utils INTERFACE)
target_include_directories(hft_utils INTERFACE ${HFT_INCLUDE_DIR})
target_link_libraries(hft_utils INTERFACE hft_options hft_warnings)
