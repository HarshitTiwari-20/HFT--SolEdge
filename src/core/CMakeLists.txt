add_library(hft_core
  event_engine.cpp
  logger.cpp
  config.cpp
)
target_include_directories(hft_core PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_core
  PUBLIC hft_memory hft_options hft_warnings Threads::Threads
)
