# grok-hft — Low-Latency Crypto Trading System (C++23)

Production-oriented, modular trading system for **SOL/USDC** (and other configurable symbols).  
It uses an institutional-style design: event-driven core, full Level-2 books, plugin strategies, hard risk controls, and a realistic backtester.

> **Reality check:** Connecting over the public internet is **not** co-located HFT.  
> A realistic goal is a **low-latency automated trading system** (internal path often sub‑ms; end‑to‑end exchange RTT typically milliseconds). Exchange latency, routing, and API limits dominate.

---

## Table of contents

1. [Features](#features)
2. [Architecture overview](#architecture-overview)
3. [Requirements & build](#requirements--build)
4. [How to use](#how-to-use)
5. [Binaries](#binaries)
6. [Configuration reference](#configuration-reference)
7. [Strategies](#strategies)
8. [Order types & execution](#order-types--execution)
9. [Risk management](#risk-management)
10. [Market data & indicators](#market-data--indicators)
11. [Backtesting](#backtesting)
12. [Logging & monitoring](#logging--monitoring)
13. [Project layout](#project-layout)
14. [Testing & benchmarks](#testing--benchmarks)
15. [Safety & disclaimer](#safety--disclaimer)

---

## Features

### Platform

| Area | What you get |
|------|----------------|
| Language | Modern **C++23**, multi-threaded, event-driven |
| Latency | Memory pools, lock-free SPSC queues, cache alignment, CPU affinity, busy-poll option |
| Market data | Full L2 book, incremental updates, sequence gap → snapshot recovery |
| Features | Best bid/ask, mid, spread, microprice, weighted mid, imbalance, VWAP, order-flow delta/CVD |
| Execution | Limit, market, IOC, FOK, post-only; cancel / cancel-replace |
| Risk | Daily loss, drawdown, position/inventory/exposure limits, kill switch, circuit breaker, filters |
| Strategies | **10** plugin strategies (enable any combination in YAML) |
| Backtest | Synthetic path or CSV replay; latency, fees, queue-style matching |
| Config | YAML — change risk, symbols, strategy params **without recompiling** |
| Logging | Console + text / CSV / JSONL / binary |
| Exchanges | Simulator (paper), scaffolds for **Binance Futures**, **Coinbase**, **CoinDCX** |
| ML-ready | Interfaces for ONNX / TensorRT / XGBoost / LightGBM (stubs only) |

### Pipeline

```
Exchange / Simulator
        │
        ▼
  Market Data Engine  →  L2 book + features
        │
        ▼
    Event Engine      →  lock-free dispatch
        │
   ┌────┴────┐
   ▼         ▼
Strategy   Risk Engine
   │         │
   └────┬────┘
        ▼
  Order Manager → Execution → Exchange adapter
```

More detail: [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) · deployment: [`docs/DEPLOYMENT.md`](docs/DEPLOYMENT.md)

---

## Architecture overview

| Module | Role |
|--------|------|
| `core` | Types, events, event engine, config loader, logger |
| `memory` | Object pool, arena, SPSC/MPSC queues, aligned types |
| `market_data` | Order book, features, indicator helpers |
| `execution` | Orders, positions, execution orchestration |
| `risk` | Pre-trade checks + kill / circuit breaker |
| `strategy` | Plugin interface + all strategies |
| `exchange` | Simulator + exchange adapter interface |
| `backtest` | Replay engine + report |
| `metrics` | Sharpe, drawdown, latency stats, etc. |
| `ml` | Future model runners (no implementation yet) |

---

## Requirements & build

### Dependencies

- **CMake** ≥ 3.20  
- **GCC** ≥ 13 or **Clang** ≥ 16 (C++23)  
- **Threads** (pthread)  
- Optional: **OpenSSL** (for full live TLS later)

### Build

```bash
# From repo root
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)

# Run tests
ctest --test-dir build --output-on-failure
```

Debug / sanitizers:

```bash
cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DHFT_ASAN=ON
cmake --build build-asan -j$(nproc)
```

CMake options:

| Option | Default | Meaning |
|--------|---------|---------|
| `HFT_BUILD_TESTS` | ON | Unit / integration / stress tests |
| `HFT_BUILD_BENCHMARKS` | ON | Microbenchmarks |
| `HFT_ENABLE_LIVE` | ON | Build `hft_live` |
| `HFT_NATIVE_ARCH` | ON | `-march=native` in Release |
| `HFT_ASAN` / `HFT_TSAN` | OFF | Sanitizers |

Binaries land in **`build/bin/`**.

---

## Trading modes (Binance & Coinbase)

This project supports **Binance Futures** and **Coinbase Exchange** only.  
CoinDCX is intentionally out of scope (use a separate project).

| Mode | `paper_trading` | `testnet` | Config file | Keys needed? | Money |
|------|-----------------|-----------|-------------|--------------|-------|
| Paper (safe) | `true` | any | `config/binance_paper.yaml` or `coinbase_paper.yaml` | No | None (simulator) |
| Binance testnet | `false` | `true` | `config/binance_testnet.yaml` | Yes | Testnet only |
| Binance mainnet | `false` | `false` | `config/binance_mainnet.yaml` | Yes | **Real** |
| Coinbase sandbox | `false` | `true` | `config/coinbase_sandbox.yaml` | Yes + passphrase | Sandbox |
| Coinbase mainnet | `false` | `false` | `config/coinbase_mainnet.yaml` | Yes + passphrase | **Real** |

```bash
# Paper (default) — no keys
./build/bin/hft_live --config config/binance_paper.yaml

# Binance futures TESTNET
export HFT_API_KEY=... HFT_API_SECRET=...
./build/bin/hft_live --config config/binance_testnet.yaml

# Binance futures MAINNET (real funds — tiny size!)
export HFT_API_KEY=... HFT_API_SECRET=...
./build/bin/hft_live --config config/binance_mainnet.yaml

# Coinbase Exchange SANDBOX
export HFT_API_KEY=... HFT_API_SECRET=... HFT_API_PASSPHRASE=...
./build/bin/hft_live --config config/coinbase_sandbox.yaml

# Coinbase MAINNET
export HFT_API_KEY=... HFT_API_SECRET=... HFT_API_PASSPHRASE=...
./build/bin/hft_live --config config/coinbase_mainnet.yaml
```

**Secrets via `.env` (recommended)**

```bash
# First time: template is committed; your secrets stay local
cp .env.template .env
# edit .env — fill keys (never commit .env)

# Option A: app auto-loads ./.env
./build/bin/hft_live --config config/binance_testnet.yaml

# Option B: activate one venue into HFT_* then run
source scripts/use_venue.sh binance_testnet
./build/bin/hft_live --config config/binance_testnet.yaml
```

| Variable | Used by |
|----------|---------|
| `HFT_API_KEY` | Active key (what YAML `api_key_env` reads) |
| `HFT_API_SECRET` | Active secret |
| `HFT_API_PASSPHRASE` | **Coinbase only** (alias: `COINBASE_PASSPHRASE`) |
| `BINANCE_TESTNET_API_KEY` / `_SECRET` | Stored Binance testnet keys |
| `BINANCE_MAINNET_API_KEY` / `_SECRET` | Stored Binance mainnet keys |
| `COINBASE_SANDBOX_*` | Stored Coinbase sandbox key/secret/passphrase |
| `COINBASE_MAINNET_*` | Stored Coinbase mainnet key/secret/passphrase |

Never put secrets in YAML. `.env` is gitignored; only `.env.template` is committed.

**What works today**

- Paper: full strategy loop with synthetic book + simulated fills  
- Live Binance: signed REST place/cancel, public depth snapshot poll, ping heartbeat  
- Live Coinbase: signed REST place/cancel, public book snapshot poll  
- Full WebSocket streaming is not required for basic live; REST poll drives MD  

### 1. Backtest (recommended first)

No API keys. Uses a synthetic SOL-like path (or optional CSV).

```bash
# Default config: market making + order book imbalance enabled
./build/bin/hft_backtest --config config/default.yaml --ticks 5000

# Reproducible path
./build/bin/hft_backtest --config config/default.yaml --ticks 10000 --seed 42

# Historical CSV (if you have one)
./build/bin/hft_backtest --config config/default.yaml --data path/to/ticks.csv
```

**CLI flags**

| Flag | Description |
|------|-------------|
| `--config PATH` | YAML config (default: `config/default.yaml`) |
| `--ticks N` | Synthetic tick count if no `--data` |
| `--seed N` | RNG seed for synthetic data |
| `--data PATH` | CSV replay file |
| `-h` / `--help` | Usage |

**CSV format** (simple):

```text
# Trade:  ts_ns,T,price,qty,side     side = B|S or BUY|SELL
# Book:   ts_ns,B,bid,ask,bid_qty,ask_qty
1700000000000000000,T,150.25,1.5,B
1700000000001000000,B,150.20,150.30,10,12
```

**Sample report**

```text
========== BACKTEST REPORT ==========
Events:          ...
Total PnL:       ...
Fees:            ...
Sharpe / Sortino / Profit Factor / Win Rate
Max Drawdown / Avg Trade / Expectancy
Inventory Risk / Latency avg & p99 (µs)
=====================================
```

Logs: `logs/backtest.log`, `logs/backtest.csv`

---

### 2. Paper live (simulator)

Runs the live process with the **in-process simulator** (no exchange keys).  
Requires `engine.paper_trading: true` (default).

```bash
./build/bin/hft_live --config config/default.yaml
# Ctrl+C to stop
```

Every second it logs equity, positions, open orders, and RSS.  
On kill-switch: cancels open orders and exits.

---

### 3. Live / testnet (advanced)

1. Set secrets (never commit them):

```bash
export HFT_API_KEY=your_key
export HFT_API_SECRET=your_secret
```

2. Edit `config/default.yaml`:

```yaml
engine:
  paper_trading: false   # use exchange adapter

exchange:
  name: binance_futures
  testnet: true
  # rest_base / ws_base already point at Binance testnet by default
```

3. Start small risk limits, one strategy, tiny `order_size`.

```bash
./build/bin/hft_live --config config/default.yaml
```

> **Note:** Binance / Coinbase / CoinDCX adapters are **scaffolds** (connect/subscribe/heartbeat shape).  
> Full production WS JSON parsing + HMAC REST signing still needs wiring for real order flow.  
> Use the **simulator / backtest** path for end-to-end strategy work today.

---

### Typical workflow

```text
1. Edit config/default.yaml  → enable 1 strategy, tight risk
2. Backtest                → ./build/bin/hft_backtest ...
3. Paper live              → paper_trading: true
4. Testnet (when live API complete) → tiny size
5. Mainnet only after long validation
```

---

## Binaries

| Binary | Purpose |
|--------|---------|
| `hft_backtest` | Run strategies on synthetic or CSV data; print performance report |
| `hft_live` | Paper (simulator) or live adapter process |
| `hft_unit_tests` | Order book, risk, indicators, positions, queues |
| `hft_integration_tests` | Full backtest smoke |
| `hft_stress_tests` | Event-engine throughput |
| `hft_bench_order_book` | Book update microbench |
| `hft_bench_queue` | SPSC queue microbench |

```bash
./build/bin/hft_unit_tests
./build/bin/hft_bench_queue
./build/bin/hft_bench_order_book
```

---

## Configuration reference

All settings live in **`config/default.yaml`**.  
You can copy it (e.g. `config/my_setup.yaml`) and pass `--config config/my_setup.yaml`.

### `engine`

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `busy_poll` | bool | `true` | Spin on empty event queue (lower latency, more CPU) |
| `paper_trading` | bool | `true` | `true` = simulator; `false` = exchange adapter |
| `md_cpu_affinity` | int | `-1` | Pin MD thread to CPU (`-1` = no pin) |
| `strategy_cpu_affinity` | int | `-1` | Strategy pin |
| `engine_cpu_affinity` | int | `-1` | Event-engine pin |
| `log_dir` | string | `logs` | Log directory |
| `log_level` | string | `info` | `trace` / `debug` / `info` / `warn` / `error` |

### `exchange`

| Key | Type | Default | Description |
|-----|------|---------|-------------|
| `name` | string | `binance_futures` | `binance_futures`, `coinbase`, `coindcx`, or sim |
| `testnet` | bool | `true` | Prefer test endpoints |
| `rest_base` | string | Binance testnet REST | REST base URL |
| `ws_base` | string | Binance testnet WS | WebSocket base URL |
| `heartbeat_sec` | int | `15` | Heartbeat / keep-alive interval |
| `reconnect_ms` | int | `1000` | Initial reconnect delay |
| `api_key_env` | string | `HFT_API_KEY` | Env var name for API key |
| `api_secret_env` | string | `HFT_API_SECRET` | Env var name for secret |

### `symbols`

List of instruments. Primary default:

```yaml
symbols:
  - id: 1
    name: SOLUSDC
    base: SOL
    quote: USDC
    tick_size: 0.01
    lot_size: 0.01
    min_qty: 0.01
    price_decimals: 2
    qty_decimals: 2
```

| Key | Description |
|-----|-------------|
| `id` | Internal numeric id (strategies reference this) |
| `name` | Exchange symbol string |
| `tick_size` / `lot_size` / `min_qty` | Trading constraints |
| `price_decimals` / `qty_decimals` | Display / formatting |

### `risk`

| Key | Unit | Default | Description |
|-----|------|---------|-------------|
| `daily_loss_limit` | USD | `500` | Kill if day PnL ≤ −limit |
| `max_drawdown` | USD | `1000` | Kill if peak−equity ≥ limit |
| `max_position` | base qty | `20` | Max abs position after order |
| `max_inventory` | base qty | `40` | Hard inventory cap |
| `max_exposure_usd` | USD | `20000` | Notional exposure cap |
| `max_order_notional` | USD | `5000` | Per-order notional cap |
| `max_slippage_bps` | bps | `15` | Reject aggressive limits too far from mid |
| `min_spread_bps` | bps | `0.5` | Spread filter (context) |
| `max_spread_bps` | bps | `50` | Block aggressive orders if spread too wide |
| `max_volatility` | fraction | `0.05` | Block aggressive orders if RV high |
| `max_rejects_per_minute` | count | `20` | Circuit breaker trigger |
| `circuit_breaker_cooldown_sec` | sec | `60` | Pause trading after trip |

### `backtest`

| Key | Default | Description |
|-----|---------|-------------|
| `data_dir` | `data` | Default data directory |
| `latency_ms` | `5.0` | Simulated exchange latency |
| `slippage_bps` | `1.0` | Slippage model parameter |
| `maker_fee_bps` | `-0.5` | Maker fee (negative = rebate) |
| `taker_fee_bps` | `2.0` | Taker fee |
| `funding_rate_8h` | `0.0001` | Funding rate (8h) for sims |
| `simulate_queue` | `true` | Queue-aware fill heuristic |
| `partial_fills` | `true` | Allow partial fills |

### `strategies` (common fields)

Every strategy entry:

```yaml
- name: market_making      # must match registered name
  id: 1                   # unique StrategyId
  enabled: true           # false = loaded but inactive
  symbol: 1               # SymbolId from symbols[]
  params:                 # strategy-specific doubles
    order_size: 0.5
```

| Field | Description |
|-------|-------------|
| `name` | Factory key (see [Strategies](#strategies)) |
| `id` | Unique id used on orders / fills |
| `enabled` | Turn strategy on/off without deleting config |
| `symbol` | Which symbol it trades |
| `params` | Free-form numeric parameters |

**Default enabled:** `market_making`, `order_book_imbalance`.  
All others are present but `enabled: false`.

---

## Strategies

All strategies implement a common plugin interface and can run **simultaneously**.  
Each signal goes through the **risk engine** before any order is sent.

### Enable / disable

```yaml
strategies:
  - name: mean_reversion
    id: 5
    enabled: true    # flip this
    symbol: 1
    params:
      zscore_entry: 2.0
      order_size: 0.1   # start small
```

### 1. Market making (`market_making`)

**Idea:** Quote both sides; earn spread; skew quotes when inventory builds; widen when volatility rises.

| Param | Default | Meaning |
|-------|---------|---------|
| `base_spread_bps` | `5.0` | Base half-spread control (bps) |
| `inventory_skew` | `0.5` | How hard to skew when long/short |
| `order_size` | `0.5` | Quote size (base) |
| `max_inventory` | `10.0` | Stop bidding/asking at inventory extremes |
| `vol_mult` | `1.0` | Spread widen factor vs realized vol |
| `tick_size` | `0.01` | Price rounding |

Orders: **post-only** limits. Requotes on a minimum interval (~50 ms).

---

### 2. Order book imbalance (`order_book_imbalance`)

**Idea:** If top-of-book bid volume ≫ ask volume (or reverse), short-term pressure may lift/drop price.

\[
\text{imbalance} = \frac{V_{bid}-V_{ask}}{V_{bid}+V_{ask}} \in [-1,1]
\]

| Param | Default | Meaning |
|-------|---------|---------|
| `imbalance_threshold` | `0.35` | \|imb\| required to trade |
| `order_size` | `0.2` | Order size |
| `levels` | `5` | Book levels for volume |
| `cooldown_ms` | `100` | Min time between signals |

Orders: **IOC** at touch (buy ask / sell bid).

---

### 3. Microprice (`microprice`)

**Idea:** Microprice weights mid by opposite-side size. If microprice ≫ mid → buy pressure; ≪ mid → sell pressure.

\[
\text{micro} = \frac{ask \cdot q_{bid} + bid \cdot q_{ask}}{q_{bid}+q_{ask}}
\]

| Param | Default | Meaning |
|-------|---------|---------|
| `divergence_bps` | `2.0` | Min \|micro−mid\| in bps |
| `order_size` | `0.2` | Order size |

---

### 4. Momentum ignition (`momentum_ignition`)

**Idea:** Detect bursts of aggressive market buys/sells (volume + consecutive same-side trades).

| Param | Default | Meaning |
|-------|---------|---------|
| `burst_volume` | `50.0` | Volume in window to fire |
| `window_ms` | `500` | Lookback window |
| `order_size` | `0.3` | Order size |
| `min_consecutive` | `3` | Min same-side streak (code default) |

---

### 5. Mean reversion (`mean_reversion`)

**Idea:** Price extends away from rolling VWAP; fade the move; exit when z-score normalizes.

| Param | Default | Meaning |
|-------|---------|---------|
| `zscore_entry` | `2.0` | Enter when \|z\| ≥ this |
| `zscore_exit` | `0.5` | Exit when z returns |
| `vwap_window` | `200` | VWAP / residual window |
| `order_size` | `0.25` | Order size |

---

### 6. Trend following (`trend_following`)

**Idea:** EMA fast/slow cross, filtered by ADX (trend strength) and order-flow bias.

| Param | Default | Meaning |
|-------|---------|---------|
| `ema_fast` | `20` | Fast EMA period |
| `ema_slow` | `50` | Slow EMA period |
| `adx_min` | `20` | Require ADX ≥ this |
| `order_size` | `0.25` | Order size |

---

### 7. Liquidity detection (`liquidity_detection`)

**Idea:** Find large “walls”; track absorption (trades eating the wall without break). Join absorption side.

| Param | Default | Meaning |
|-------|---------|---------|
| `wall_multiplier` | `5.0` | Level size vs average = wall |
| `order_size` | `0.2` | Order size |

---

### 8. Statistical arbitrage framework (`stat_arb`)

**Idea:** Reusable residual framework. With only SOL/USDC, spread ≈ price − β·VWAP (pairs-ready for multi-symbol later). Hedge ratio via OLS.

| Param | Default | Meaning |
|-------|---------|---------|
| `zscore_entry` | `2.0` | Enter on residual z |
| `zscore_exit` | `0.5` | Exit threshold |
| `lookback` | `500` | History for β / z |
| `order_size` | `0.2` | Order size |

---

### 9. Volume profile (`volume_profile`)

**Idea:** Build volume histogram → Point of Control (POC), high/low volume nodes. Fade extremes toward POC; optional LVN breakouts.

| Param | Default | Meaning |
|-------|---------|---------|
| `bins` | `50` | Histogram bins |
| `order_size` | `0.2` | Order size |

---

### 10. Order flow (`order_flow`)

**Idea:** Aggressive buy vs sell volume → delta & cumulative volume delta (CVD). Trade when window delta exceeds threshold.

| Param | Default | Meaning |
|-------|---------|---------|
| `delta_threshold` | `20.0` | \|delta\| to trigger |
| `order_size` | `0.2` | Order size |
| `window_ms` | `1000` | Delta reset window |

---

### Strategy tips

- Enable **one** strategy first; measure; then combine carefully.  
- MM + aggressive taker strategies can fight each other on inventory.  
- Always set **small** `order_size` and tight **risk** for first runs.  
- Parameter changes need **no rebuild** — only restart the process / re-run backtest.

---

## Order types & execution

| Type | Behavior in system |
|------|--------------------|
| Limit | Resting GTC-style limit |
| Market | Aggressive; treated with IOC-style fill path |
| IOC | Immediate-or-cancel at limit / touch |
| FOK | Fill entire size or cancel |
| Post-only | Maker only; reject if would take |

Also supported in order manager:

- Cancel by client order id  
- Cancel-replace (native replace if adapter supports it; else cancel + place)  
- Cancel-all (symbol or all)  
- Queue-ahead estimate on the book (`OrderBook::queue_ahead`)

Flow:

```text
StrategySignal → RiskEngine.check_order → OrderManager.place → Exchange/Simulator
Fill → OrderManager → Event bus → PositionManager + Strategy.on_fill
```

---

## Risk management

Every new/replace order is checked. Failures are logged and **not** sent.

| Control | Effect |
|---------|--------|
| Kill switch | Blocks all new orders; live process can cancel-all |
| Daily loss | Auto-kill when day PnL breaches limit |
| Max drawdown | Auto-kill from peak equity |
| Position / inventory | Blocks orders that would exceed caps |
| Max exposure / order notional | Notional guards |
| Spread filter | Blocks aggressive orders in wide markets |
| Volatility filter | Blocks aggressive orders when RV is high |
| Slippage protection | Rejects limits too far through mid |
| Circuit breaker | After reject burst, cool-down period |

Reset kill only after you understand why it fired (operator action in code/API).

---

## Market data & indicators

### Book-derived features

- Best bid / best ask / mid / spread (price & bps)  
- Microprice, weighted mid  
- Order book imbalance (N levels)  
- Side VWAP over N levels  
- Queue position estimate  

### Indicators (no external libs)

EMA, SMA, rolling VWAP, ATR, RSI, MACD, Bollinger Bands, Donchian, ADX, order-flow delta/CVD, realized volatility, z-score helpers.

---

## Backtesting

**What is simulated**

- Tick / book updates (synthetic random walk or CSV)  
- Matching aggressive orders against BBO  
- Resting orders filled when trades print through price  
- Latency (config `latency_ms`)  
- Maker/taker fee signs in simulator path  
- Performance report (Sharpe, Sortino, PF, win rate, DD, latency, inventory risk)

**What is not perfect**

- Full exchange queue priority, funding schedules, liquidations, and multi-venue routing  
- Synthetic data is for plumbing/strategy smoke tests — validate on real history before capital  

---

## Logging & monitoring

### Logs

| Sink | Path (typical) | Notes |
|------|----------------|-------|
| Console | stdout/stderr | Always useful for live |
| Text | `logs/*.log` | Human-readable |
| CSV | `logs/*.csv` | `ts_ns,level,component,message` |
| JSONL | `logs/*.jsonl` | Structured lines |
| Binary | optional | Compact record format |

### Live monitor fields

- Equity, realized / unrealized PnL  
- Per-symbol position & average entry  
- Open order count  
- Process RSS (KB)  
- Kill-switch state  

---

## Project layout

```text
grok-hft/
├── CMakeLists.txt
├── README.md                 ← this file
├── config/
│   └── default.yaml          ← main configuration
├── docs/
│   ├── ARCHITECTURE.md
│   └── DEPLOYMENT.md
├── include/hft/              ← public headers
│   ├── core/ market_data/ execution/ risk/
│   ├── strategy/strategies/  ← strategy headers
│   ├── exchange/ backtest/ metrics/ ml/ ...
├── src/                      ← implementations
│   ├── app/                  ← hft_backtest, hft_live
│   ├── strategy/strategies/  ← strategy sources
│   └── ...
├── tests/
│   ├── unit/ integration/ stress/ benchmarks/
└── build/bin/                ← after cmake build
```

---

## Testing & benchmarks

```bash
ctest --test-dir build --output-on-failure

./build/bin/hft_unit_tests
./build/bin/hft_integration_tests
./build/bin/hft_stress_tests
./build/bin/hft_bench_order_book
./build/bin/hft_bench_queue
```

| Suite | Covers |
|-------|--------|
| Unit | SPSC queue, order book, indicators, positions, risk |
| Integration | End-to-end synthetic backtest with strategies |
| Stress | Event publish/dispatch throughput |
| Benchmarks | Book update rate, SPSC Mops/sec |

---

## Safety & disclaimer

- **Educational / research** software. No warranty of fitness for trading.  
- Crypto trading can result in **total loss of capital**.  
- Never run with real funds until you fully understand risk limits, fill quality, and failure modes.  
- Prefer: backtest → paper → testnet → tiny live size.  
- Store API keys only in environment variables or a secrets manager — **not** in git.

---

## Quick recipe cheatsheet

```bash
# Build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)

# Smoke test
ctest --test-dir build --output-on-failure

# Backtest MM + imbalance (defaults)
./build/bin/hft_backtest --config config/default.yaml --ticks 5000 --seed 1

# Enable only mean reversion: edit config → strategies → set enabled flags, then:
./build/bin/hft_backtest --config config/default.yaml --ticks 10000

# Paper process
./build/bin/hft_live --config config/default.yaml
```

For deeper ops (CPU isolation, testnet checklist, production follow-ups), see **[`docs/DEPLOYMENT.md`](docs/DEPLOYMENT.md)**.
