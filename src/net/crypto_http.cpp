#include "hft/net/crypto_http.hpp"
#include "hft/core/logger.hpp"

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <vector>

namespace hft::net {
namespace {

std::string to_hex(const unsigned char* data, std::size_t len) {
  std::ostringstream oss;
  oss << std::hex << std::setfill('0');
  for (std::size_t i = 0; i < len; ++i) {
    oss << std::setw(2) << static_cast<int>(data[i]);
  }
  return oss.str();
}

}  // namespace

std::string base64_encode(const std::uint8_t* data, std::size_t len) {
  static const char* kTbl =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(((len + 2) / 3) * 4);
  for (std::size_t i = 0; i < len; i += 3) {
    const std::uint32_t n = (static_cast<std::uint32_t>(data[i]) << 16) |
                            ((i + 1 < len) ? (static_cast<std::uint32_t>(data[i + 1]) << 8) : 0) |
                            ((i + 2 < len) ? static_cast<std::uint32_t>(data[i + 2]) : 0);
    out.push_back(kTbl[(n >> 18) & 63]);
    out.push_back(kTbl[(n >> 12) & 63]);
    out.push_back((i + 1 < len) ? kTbl[(n >> 6) & 63] : '=');
    out.push_back((i + 2 < len) ? kTbl[n & 63] : '=');
  }
  return out;
}

std::string hmac_sha256_hex(std::string_view key, std::string_view data) {
  unsigned char md[EVP_MAX_MD_SIZE];
  unsigned int md_len = 0;
  HMAC(EVP_sha256(), key.data(), static_cast<int>(key.size()),
       reinterpret_cast<const unsigned char*>(data.data()), data.size(), md, &md_len);
  return to_hex(md, md_len);
}

std::string hmac_sha256_base64(std::string_view key, std::string_view data) {
  unsigned char md[EVP_MAX_MD_SIZE];
  unsigned int md_len = 0;
  HMAC(EVP_sha256(), key.data(), static_cast<int>(key.size()),
       reinterpret_cast<const unsigned char*>(data.data()), data.size(), md, &md_len);
  return base64_encode(md, md_len);
}

std::string url_encode(std::string_view s) {
  std::ostringstream oss;
  oss << std::hex << std::uppercase;
  for (unsigned char c : s) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      oss << static_cast<char>(c);
    } else {
      oss << '%' << std::setw(2) << std::setfill('0') << static_cast<int>(c);
    }
  }
  return oss.str();
}

HttpResult http_request(std::string_view method, std::string_view url,
                        const std::vector<std::string>& headers, std::string_view body,
                        int timeout_sec) {
  HttpResult r;
  // Build: curl -sS -X METHOD -w '\n%{http_code}' [headers] [-d body] URL
  std::ostringstream cmd;
  cmd << "curl -sS --max-time " << timeout_sec << " -X " << method;
  cmd << " -w '\\n%{http_code}'";
  for (const auto& h : headers) {
    // escape single quotes in header
    std::string esc;
    for (char c : h) {
      if (c == '\'') esc += "'\\''";
      else esc += c;
    }
    cmd << " -H '" << esc << "'";
  }
  if (!body.empty() && (method == "POST" || method == "PUT" || method == "DELETE")) {
    std::string esc;
    for (char c : body) {
      if (c == '\'') esc += "'\\''";
      else esc += c;
    }
    cmd << " -d '" << esc << "'";
  }
  {
    std::string esc;
    for (char c : url) {
      if (c == '\'') esc += "'\\''";
      else esc += c;
    }
    cmd << " '" << esc << "'";
  }
  cmd << " 2>/tmp/hft_curl_err.txt";

  FILE* pipe = popen(cmd.str().c_str(), "r");
  if (!pipe) {
    r.error = "popen(curl) failed — is curl installed?";
    return r;
  }
  std::string raw;
  char buf[4096];
  while (fgets(buf, sizeof(buf), pipe)) raw += buf;
  const int rc = pclose(pipe);
  if (rc != 0 && raw.empty()) {
    r.error = "curl failed (exit " + std::to_string(rc) + ")";
    return r;
  }

  // Last line is HTTP status
  auto pos = raw.find_last_of('\n');
  if (pos == std::string::npos) {
    r.body = raw;
    r.status = 0;
    r.error = "no status line from curl";
    return r;
  }
  // Handle body ending with newline before status
  std::string status_str = raw.substr(pos + 1);
  while (!status_str.empty() && (status_str.back() == '\n' || status_str.back() == '\r'))
    status_str.pop_back();
  r.body = raw.substr(0, pos);
  // trim trailing newline from body
  while (!r.body.empty() && (r.body.back() == '\n' || r.body.back() == '\r')) r.body.pop_back();
  try {
    r.status = std::stoi(status_str);
  } catch (...) {
    r.status = 0;
    r.error = "bad status: " + status_str;
  }
  return r;
}

std::string json_string_field(std::string_view json, std::string_view key) {
  const std::string pat = "\"" + std::string(key) + "\"";
  auto p = json.find(pat);
  if (p == std::string_view::npos) return {};
  p = json.find(':', p + pat.size());
  if (p == std::string_view::npos) return {};
  ++p;
  while (p < json.size() && (json[p] == ' ' || json[p] == '\t')) ++p;
  if (p >= json.size()) return {};
  if (json[p] == '"') {
    ++p;
    std::string out;
    while (p < json.size() && json[p] != '"') {
      if (json[p] == '\\' && p + 1 < json.size()) {
        out.push_back(json[p + 1]);
        p += 2;
        continue;
      }
      out.push_back(json[p++]);
    }
    return out;
  }
  // number / bare token
  std::string out;
  while (p < json.size() && json[p] != ',' && json[p] != '}' && json[p] != ' ') {
    out.push_back(json[p++]);
  }
  return out;
}

std::int64_t json_int_field(std::string_view json, std::string_view key, std::int64_t def) {
  auto s = json_string_field(json, key);
  if (s.empty()) return def;
  try {
    return std::stoll(s);
  } catch (...) {
    return def;
  }
}

}  // namespace hft::net
