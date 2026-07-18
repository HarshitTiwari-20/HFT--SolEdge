# HFT System Architecture — SOL/USDC Low-Latency Trading

## Design Philosophy

This system targets **low-latency automated crypto trading** (sub-millisecond internal path,
milliseconds end-to-end via public exchange APIs). True co-located institutional HFT is not
achievable over public internet; the design still applies institutional practices:

- Zero-copy / preallocated memory
- Lock-free SPSC/MPSC queues between threads
- Cache-line alignment of hot paths
- Event-driven, multi-threaded pipeline
- Hard risk controls before every order
- Modular strategy plugins

## High-Level Pipeline

```
Exchange WS/REST
      │
      ▼
┌─────────────────┐
│ Market Data     │  normalize → order book → features
│ Engine          │
└────────┬────────┘
         │ MarketEvent (lock-free queue)
         ▼
┌─────────────────┐
│ Event Engine    │  dispatch to strategies / risk / metrics
└────────┬────────┘
         │
    ┌────┴────┐
    ▼         ▼
┌────────┐ ┌────────────┐
│Strategy│ │  Risk      │
│Engine  │ │  Engine    │
└───┬────┘ └─────┬──────┘
    │ signals    │ approve/reject
    ▼            ▼
┌─────────────────┐
│ Order Manager   │  state machine, cancel/replace
└────────┬────────┘
         │
         ▼
┌─────────────────┐
│ Execution       │  exchange adapter (Binance / Coinbase / CoinDCX)
│ Engine          │
└─────────────────┘
```

## Modules

| Module | Responsibility |
|--------|----------------|
| `core` | Types, time, events, config, logger, metrics hooks |
| `memory` | Arena, object pool, aligned allocators |
| `market_data` | L2 book, trades, features (mid, microprice, imbalance, VWAP) |
| `execution` | Order manager, position manager, smart routing |
| `risk` | Limits, kill switch, circuit breakers |
| `strategy` | Plugin interface + 10 institutional strategies |
| `exchange` | WS/REST adapters with reconnect, heartbeat, sequence checks |
| `backtest` | Tick/book replay, latency/slippage/queue simulation |
| `metrics` | Sharpe, drawdown, latency histograms |
| `ml` | Future ONNX/TensorRT/XGBoost/LightGBM interfaces |
| `net` | Minimal WebSocket/HTTP helpers (or libcurl/boost optional) |

## Threading Model

1. **I/O thread(s)** — WebSocket read, parse into preallocated buffers
2. **MD thread** — book updates, feature computation
3. **Strategy thread** — strategies run on market events
4. **Risk + OM thread** — risk gate + order state (can share strategy thread if single-process retail)
5. **Execution I/O** — REST/WS order path
6. **Logger thread** — async structured / binary log drain

Hot path: MD → Strategy → Risk → Order Manager should avoid locks; use SPSC queues.

## Exchange Abstraction

`IExchangeAdapter` provides:

- Market data subscribe (depth, trades)
- Place / cancel / replace order
- Account / position queries
- Heartbeat, reconnect, sequence validation

Concrete: `BinanceFuturesAdapter`, `CoinbaseDerivativesAdapter`, `CoinDCXDerivativesAdapter`.

Primary development target: **Binance USD-M Futures** (SOLUSDC or SOLUSDT) for liquidity and API maturity.

## Configuration

YAML under `config/` — risk, symbols, strategy params, exchange credentials (env-overridable).
No recompile for parameter changes.

## Build Stages

Each library is a CMake target that compiles independently:

1. `hft_core` → 2. `hft_memory` → 3. `hft_market_data` → 4. `hft_execution`
→ 5. `hft_risk` → 6. `hft_strategy` → 7. `hft_exchange` → 8. `hft_backtest`
→ 9. `hft_metrics` → 10. `hft_app` + tests

## Realistic Expectations

Public REST/WS latency is typically **1–50+ ms** depending on region and exchange load.
Optimize internal path, risk correctness, and strategy quality first; micro-optimizations
second. Always paper-trade before live capital.
