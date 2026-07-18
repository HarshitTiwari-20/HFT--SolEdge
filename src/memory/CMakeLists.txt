add_library(hft_memory INTERFACE)
target_include_directories(hft_memory INTERFACE ${HFT_INCLUDE_DIR})
target_link_libraries(hft_memory INTERFACE hft_options hft_warnings)
