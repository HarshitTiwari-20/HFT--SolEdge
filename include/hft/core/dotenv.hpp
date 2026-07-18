#pragma once

#include <cstdlib>
#include <fstream>
#include <string>

namespace hft {

/// Load KEY=VALUE pairs from a .env file into the process environment.
/// - Skips blank lines and comments (# ...)
/// - Does not override existing env vars unless overwrite=true
/// - Strips optional surrounding quotes
/// Returns number of variables applied.
inline int load_dotenv(const std::string& path = ".env", bool overwrite = false) {
  std::ifstream in(path);
  if (!in) return 0;

  int applied = 0;
  std::string line;
  while (std::getline(in, line)) {
    // trim
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
      line.pop_back();
    std::size_t start = 0;
    while (start < line.size() && (line[start] == ' ' || line[start] == '\t')) ++start;
    if (start >= line.size()) continue;
    if (line[start] == '#') continue;

    // optional "export "
    if (line.compare(start, 7, "export ") == 0) start += 7;

    const auto eq = line.find('=', start);
    if (eq == std::string::npos) continue;

    std::string key = line.substr(start, eq - start);
    std::string val = line.substr(eq + 1);
    while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
    while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) val.erase(val.begin());
    if (val.size() >= 2 &&
        ((val.front() == '"' && val.back() == '"') ||
         (val.front() == '\'' && val.back() == '\''))) {
      val = val.substr(1, val.size() - 2);
    }
    if (key.empty()) continue;

    if (!overwrite) {
      if (const char* existing = std::getenv(key.c_str()); existing && *existing) {
        continue;
      }
    }
    // setenv: 1 = overwrite
    if (setenv(key.c_str(), val.c_str(), overwrite ? 1 : 0) == 0) ++applied;
  }
  return applied;
}

/// Try common locations: .env, ../.env, path next to config.
inline int load_dotenv_auto(bool overwrite = false) {
  const char* candidates[] = {".env", "./.env", "../.env"};
  for (const char* p : candidates) {
    const int n = load_dotenv(p, overwrite);
    if (n > 0) return n;
    // file exists but empty still counts as "found"
    std::ifstream probe(p);
    if (probe) return 0;
  }
  return -1;  // not found
}

}  // namespace hft
