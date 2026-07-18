add_library(hft_net
  crypto_http.cpp
)
target_include_directories(hft_net PUBLIC ${HFT_INCLUDE_DIR})
target_link_libraries(hft_net
  PUBLIC hft_core hft_options hft_warnings
  PRIVATE OpenSSL::SSL OpenSSL::Crypto
)
