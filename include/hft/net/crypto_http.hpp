#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace hft::net {

struct HttpResult {
  int status{0};
  std::string body;
  std::string error;
  [[nodiscard]] bool ok() const { return status >= 200 && status < 300 && error.empty(); }
};

/// HMAC-SHA256 → lowercase hex (Binance style).
[[nodiscard]] std::string hmac_sha256_hex(std::string_view key, std::string_view data);

/// HMAC-SHA256 → base64 (Coinbase Exchange style).
[[nodiscard]] std::string hmac_sha256_base64(std::string_view key, std::string_view data);

/// Base64 encode arbitrary bytes.
[[nodiscard]] std::string base64_encode(const std::uint8_t* data, std::size_t len);

/// HTTP GET/POST via system `curl` (no libcurl-dev required).
/// `headers` are full header lines without trailing CRLF, e.g. "X-MBX-APIKEY: xxx"
[[nodiscard]] HttpResult http_request(std::string_view method,
                                      std::string_view url,
                                      const std::vector<std::string>& headers = {},
                                      std::string_view body = {},
                                      int timeout_sec = 15);

[[nodiscard]] inline HttpResult http_get(std::string_view url,
                                         const std::vector<std::string>& headers = {}) {
  return http_request("GET", url, headers, {}, 15);
}

[[nodiscard]] inline HttpResult http_post(std::string_view url,
                                          const std::vector<std::string>& headers,
                                          std::string_view body) {
  return http_request("POST", url, headers, body, 15);
}

[[nodiscard]] inline HttpResult http_delete(std::string_view url,
                                            const std::vector<std::string>& headers = {},
                                            std::string_view body = {}) {
  return http_request("DELETE", url, headers, body, 15);
}

/// Minimal JSON string field extract: "key":"value" or "key":123
[[nodiscard]] std::string json_string_field(std::string_view json, std::string_view key);
[[nodiscard]] std::int64_t json_int_field(std::string_view json, std::string_view key, std::int64_t def = 0);

/// URL-encode query component.
[[nodiscard]] std::string url_encode(std::string_view s);

}  // namespace hft::net
