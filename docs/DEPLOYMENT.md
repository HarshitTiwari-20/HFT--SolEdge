# Deployment Guide

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DHFT_NATIVE_ARCH=ON
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```

Debug with sanitizers:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DHFT_ASAN=ON
cmake --build build-asan -j$(nproc)
```

## Binaries

| Binary | Purpose |
|--------|---------|
| `hft_backtest` | Replay / synthetic backtest + performance report |
| `hft_live` | Paper (simulator) or live adapter process |
| `hft_unit_tests` | Unit tests |
| `hft_bench_*` | Microbenchmarks |

## Configuration

Edit `config/default.yaml`. No recompile required for risk/strategy params.

Secrets via environment (never commit keys):

```bash
export HFT_API_KEY=...
export HFT_API_SECRET=...
```

## Paper trading first

```bash
./build/hft_live --config config/default.yaml
# engine.paper_trading: true  → SimulatorExchange
```

## Live checklist

1. Set `engine.paper_trading: false`
2. Select exchange in YAML (`binance_futures` / `coinbase` / `coindcx`)
3. Use **testnet** endpoints until order path is fully validated
4. Wire real WebSocket/REST (OpenSSL + Beast/libwebsockets) into `src/exchange/*`
5. Start with tiny size and max risk limits very tight
6. Confirm kill switch + cancel-all on SIGINT / kill event
7. Monitor logs under `logs/`

## Latency tips (Linux)

- Pin threads: `engine_cpu_affinity`, `md_cpu_affinity` in YAML
- `isolcpus` + `taskset` for strategy/engine cores
- Prefer same region as exchange (e.g. AWS ap-northeast-1 for Binance Japan)
- Busy poll only on dedicated cores
- Disable frequency scaling: `cpupower frequency-set -g performance`

## Realistic expectations

Public REST/WS crypto APIs: typically **1–50+ ms** RTT. Internal path targets
**sub-millisecond** event handling. Do not expect co-location-class HFT edge
without exchange co-lo and proprietary links.

## Operations

- Structured logs: text / CSV / JSONL / binary
- Monitor: equity, position, open orders, RSS
- Daily loss / drawdown kill switch auto-halts
- Circuit breaker on reject bursts

## Next production steps

1. Complete Binance WS JSON parser + HMAC REST signing (OpenSSL)
2. Persist fills / orders to durable store
3. Grafana/Prometheus exporter from metrics module
4. Plug ONNX models via `hft::ml::IModelRunner`
5. Multi-symbol and multi-account
