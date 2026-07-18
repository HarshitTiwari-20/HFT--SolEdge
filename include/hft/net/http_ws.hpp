#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace hft::net {

/// Minimal networking abstractions. Plug in Beast/libcurl/libwebsockets for production.

struct HttpResponse {
  int status{0};
  std::string body;
  bool ok() const { return status >= 200 && status < 300; }
};

class IHttpClient {
public:
  virtual ~IHttpClient() = default;
  virtual HttpResponse get(std::string_view url, std::string_view headers = {}) = 0;
  virtual HttpResponse post(std::string_view url, std::string_view body,
                            std::string_view headers = {}) = 0;
};

class IWebSocket {
public:
  virtual ~IWebSocket() = default;
  using MessageHandler = std::function<void(std::string_view)>;
  virtual bool connect(std::string_view url) = 0;
  virtual void close() = 0;
  virtual bool send(std::string_view msg) = 0;
  virtual void set_handler(MessageHandler h) = 0;
  [[nodiscard]] virtual bool connected() const = 0;
};

/// Stub implementations (no network) for offline builds.
class NullHttpClient : public IHttpClient {
public:
  HttpResponse get(std::string_view, std::string_view) override { return {0, {}}; }
  HttpResponse post(std::string_view, std::string_view, std::string_view) override {
    return {0, {}};
  }
};

class NullWebSocket : public IWebSocket {
public:
  bool connect(std::string_view) override { return false; }
  void close() override {}
  bool send(std::string_view) override { return false; }
  void set_handler(MessageHandler h) override { handler_ = std::move(h); }
  bool connected() const override { return false; }

private:
  MessageHandler handler_;
};

}  // namespace hft::net
