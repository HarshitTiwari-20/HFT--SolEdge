add_library(hft_risk
  risk_engine.cpp
)
target_include_directories(hft_risk PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_risk PUBLIC hft_execution hft_core hft_options hft_warnings)
