#pragma once

#include "hft/core/types.hpp"
#include "hft/market_data/market_data_engine.hpp"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace hft::ml {

/// Feature vector for model inference (preallocated).
struct FeatureVector {
  static constexpr std::size_t kMax = 64;
  std::array<float, kMax> data{};
  std::size_t size{0};

  void push(float v) {
    if (size < kMax) data[size++] = v;
  }
};

struct Prediction {
  float score{0};          // e.g. edge / direction
  float confidence{0};
  std::array<float, 8> extra{};
};

/// Abstract model runner — implement with ONNX Runtime / TensorRT later.
class IModelRunner {
public:
  virtual ~IModelRunner() = default;
  virtual bool load(std::string_view path) = 0;
  [[nodiscard]] virtual bool ready() const = 0;
  virtual Prediction predict(const FeatureVector& features) = 0;
  [[nodiscard]] virtual std::string_view backend() const = 0;
};

/// ONNX Runtime placeholder
class OnnxModelRunner : public IModelRunner {
public:
  bool load(std::string_view path) override {
    path_ = std::string(path);
    // Ort::Session creation goes here
    loaded_ = false;
    return false;
  }
  bool ready() const override { return loaded_; }
  Prediction predict(const FeatureVector&) override { return {}; }
  std::string_view backend() const override { return "onnxruntime"; }

private:
  std::string path_;
  bool loaded_{false};
};

/// TensorRT placeholder
class TensorRTModelRunner : public IModelRunner {
public:
  bool load(std::string_view path) override {
    path_ = std::string(path);
    loaded_ = false;
    return false;
  }
  bool ready() const override { return loaded_; }
  Prediction predict(const FeatureVector&) override { return {}; }
  std::string_view backend() const override { return "tensorrt"; }

private:
  std::string path_;
  bool loaded_{false};
};

/// XGBoost placeholder (C API)
class XGBoostModelRunner : public IModelRunner {
public:
  bool load(std::string_view path) override {
    path_ = std::string(path);
    loaded_ = false;
    return false;
  }
  bool ready() const override { return loaded_; }
  Prediction predict(const FeatureVector&) override { return {}; }
  std::string_view backend() const override { return "xgboost"; }

private:
  std::string path_;
  bool loaded_{false};
};

/// LightGBM placeholder
class LightGBMModelRunner : public IModelRunner {
public:
  bool load(std::string_view path) override {
    path_ = std::string(path);
    loaded_ = false;
    return false;
  }
  bool ready() const override { return loaded_; }
  Prediction predict(const FeatureVector&) override { return {}; }
  std::string_view backend() const override { return "lightgbm"; }

private:
  std::string path_;
  bool loaded_{false};
};

/// Build features from MarketFeatures for future ML strategies.
inline FeatureVector features_from_market(const MarketFeatures& f) {
  FeatureVector v;
  v.push(static_cast<float>(price_to_double(f.mid)));
  v.push(static_cast<float>(price_to_double(f.micro)));
  v.push(static_cast<float>(f.spread_bps));
  v.push(static_cast<float>(f.imbalance));
  v.push(static_cast<float>(f.vwap));
  v.push(static_cast<float>(f.realized_vol));
  v.push(static_cast<float>(f.ofi_delta));
  v.push(static_cast<float>(f.cvd));
  return v;
}

enum class ModelBackend { Onnx, TensorRT, XGBoost, LightGBM };

inline std::unique_ptr<IModelRunner> make_model_runner(ModelBackend b) {
  switch (b) {
    case ModelBackend::Onnx: return std::make_unique<OnnxModelRunner>();
    case ModelBackend::TensorRT: return std::make_unique<TensorRTModelRunner>();
    case ModelBackend::XGBoost: return std::make_unique<XGBoostModelRunner>();
    case ModelBackend::LightGBM: return std::make_unique<LightGBMModelRunner>();
  }
  return std::make_unique<OnnxModelRunner>();
}

}  // namespace hft::ml
