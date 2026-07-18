add_library(hft_execution
  order_manager.cpp
  position_manager.cpp
  execution_engine.cpp
)
target_include_directories(hft_execution PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_execution PUBLIC hft_core hft_options hft_warnings)
