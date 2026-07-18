# Configuration guide — funds, leverage, and order size

This document explains how to size the bot for a **small wallet** (e.g. **2–5 USDC**) and high **leverage** (**20x–25x**), and how that maps to YAML settings.

---

## Important reality

With **$2–5 USDC** and **20–25x** leverage you trade a **very small notional**, and **liquidation risk is high**. One adverse move can wipe the account. Prefer **testnet** (and paper mode) before mainnet.

This bot does **not** set leverage by itself (unless you add an API call later). Leverage is an **exchange / account setting** on Binance Futures. The bot only chooses:

- **Order size** (base qty, e.g. SOL)
- **Risk caps** (position, notional, daily loss, etc.)

---

## How the numbers work

| Concept | Formula | Example (SOL ≈ $150, 20x, $4 wallet) |
|--------|---------|--------------------------------------|
| Max notional (rough) | `wallet × leverage` | $4 × 20 = **$80** |
| Order notional | `order_size × price` | `0.01 × 150` = **$1.50** |
| Margin for that order | `notional / leverage` | $1.50 / 20 ≈ **$0.075** |
| Safe single order | Stay well below max | e.g. **0.01 SOL** (min lot if allowed) |

### Suggested micro sizing (2–5 USDC)

- **`order_size: 0.01`** (exchange min lot, if allowed)
- **`max_position` / `max_inventory`**: about `0.03`–`0.05` SOL  
- **`max_order_notional`**: about `$3`–`$5`  
- **`max_exposure_usd`**: about `$10`–`$15`  
- **`daily_loss_limit`**: about `$1`–`$2` (large % of a $4 wallet)

---

## Step 1 — Set leverage on Binance

1. Open **Binance USD-M Futures** (testnet or mainnet).
2. Select **SOLUSDC** or **SOLUSDT** (must match `symbols[].name` in YAML).
3. Set **Leverage** to **20** or **25**.
4. Prefer **Isolated** margin for a tiny account.
5. Confirm funds are in the **Futures** wallet (not only spot).

Leverage is **not** controlled by `order_size` alone. Changing YAML does not turn on 20x by itself.

---

## Step 2 — Use the micro config (or copy its numbers)

Preset file:

```text
config/binance_micro.yaml
```

### Run

```bash
# Paper first (no keys, no real money)
./build/bin/hft_live --config config/binance_paper.yaml

# Live micro (after leverage set on exchange + keys in .env)
source scripts/use_venue.sh binance_mainnet   # or binance_testnet
./build/bin/hft_live --config config/binance_micro.yaml
```

### Key YAML knobs

```yaml
risk:
  daily_loss_limit: 1.5      # stop the day if lose ~$1.5
  max_drawdown: 2.5
  max_position: 0.05         # max |SOL| inventory
  max_inventory: 0.05
  max_exposure_usd: 15.0     # max position notional in USDC
  max_order_notional: 5.0    # one order max ~$5 notional

strategies:
  - name: market_making
    enabled: true
    params:
      order_size: 0.01       # SOL per order (tiny)
      max_inventory: 0.03
  - name: order_book_imbalance
    enabled: false           # keep one strategy only at micro size
```

### Testnet variant

In the same style of config:

```yaml
exchange:
  testnet: true
  rest_base: https://testnet.binancefuture.com
  ws_base: wss://stream.binancefuture.com

symbols:
  - id: 1
    name: SOLUSDT            # often USDT on testnet — verify on exchange
```

---

## Wallet → settings (quick table)

Assume SOL ≈ **$150**:

| Wallet | Leverage | Max notional (rough) | Suggested `order_size` | Suggested `max_position` |
|--------|----------|----------------------|-------------------------|---------------------------|
| $2 | 20x | ~$40 | `0.01` | `0.02`–`0.03` |
| $3 | 20x | ~$60 | `0.01` | `0.03`–`0.04` |
| $5 | 20–25x | ~$100–125 | `0.01` | `0.04`–`0.05` |

If Binance **min qty** is higher than your size, orders will reject — check symbol filters on the exchange.

---

## What to edit for your goal

| Goal | Where |
|------|--------|
| Leverage 20–25x | **Binance UI** (or future API `POST /fapi/v1/leverage`) |
| Smaller trades | `strategies[].params.order_size` |
| Cap inventory | `risk.max_position`, `risk.max_inventory`, strategy `max_inventory` |
| Cap $ exposure | `risk.max_exposure_usd`, `risk.max_order_notional` |
| Stop after small loss | `risk.daily_loss_limit`, `risk.max_drawdown` |
| Paper vs real | `engine.paper_trading: true/false` |
| Testnet vs mainnet | `exchange.testnet: true/false` + correct `rest_base` / `ws_base` |

---

## Mode configs (reference)

| Config file | Mode |
|-------------|------|
| `config/default.yaml` | Paper (default safe) |
| `config/binance_paper.yaml` | Paper, Binance-style symbol |
| `config/binance_testnet.yaml` | Live Binance testnet |
| `config/binance_mainnet.yaml` | Live Binance mainnet |
| `config/binance_micro.yaml` | Live micro wallet (2–5 USDC style limits) |
| `config/coinbase_paper.yaml` | Paper Coinbase-style |
| `config/coinbase_sandbox.yaml` | Live Coinbase sandbox |
| `config/coinbase_mainnet.yaml` | Live Coinbase mainnet |

Secrets: use **`.env`** (see `.env.template`). Never put keys in YAML.

```bash
cp .env.template .env   # if needed
# edit .env with keys
source scripts/use_venue.sh binance_testnet
./build/bin/hft_live --config config/binance_micro.yaml
```

---

## Risk section (all keys)

| Key | Unit | Meaning |
|-----|------|---------|
| `daily_loss_limit` | USDC | Kill / stop if day PnL ≤ −limit |
| `max_drawdown` | USDC | Kill if peak−equity ≥ limit |
| `max_position` | base (SOL) | Max absolute position after order |
| `max_inventory` | base (SOL) | Hard inventory cap |
| `max_exposure_usd` | USDC | Max \|position\| × price |
| `max_order_notional` | USDC | Max one-order notional |
| `max_slippage_bps` | bps | Reject limits too far from mid |
| `max_spread_bps` | bps | Block aggressive orders if spread wide |
| `max_volatility` | fraction | Block aggressive orders if vol high |
| `max_rejects_per_minute` | count | Circuit breaker |
| `circuit_breaker_cooldown_sec` | sec | Pause after reject burst |

---

## Strategy size params

Common params:

| Param | Meaning |
|-------|---------|
| `order_size` | Base size per order (SOL) |
| `max_inventory` | Strategy soft inventory cap (MM) |
| `base_spread_bps` | MM quote width |
| `inventory_skew` | MM skew when long/short |
| `cooldown_ms` | Min time between signals (OBI etc.) |

Enable **one** strategy for micro accounts.

---

## Safety checklist

1. Paper or **testnet** before mainnet.  
2. Set leverage **on Binance** (Isolated).  
3. Use **`binance_micro.yaml`** (or same limits).  
4. **One** strategy, **`order_size: 0.01`**.  
5. Watch rejects, position, and liquidation price on the exchange UI.  
6. Expect **total loss** risk at 20–25x on $2–5.

---

## Example micro risk block (copy-paste)

```yaml
risk:
  daily_loss_limit: 1.5
  max_drawdown: 2.5
  max_position: 0.05
  max_inventory: 0.05
  max_exposure_usd: 15.0
  max_order_notional: 5.0
  max_slippage_bps: 15.0
  max_spread_bps: 40.0
  max_volatility: 0.06
  max_rejects_per_minute: 10
  circuit_breaker_cooldown_sec: 180
```

```yaml
strategies:
  - name: market_making
    id: 1
    enabled: true
    symbol: 1
    params:
      base_spread_bps: 12.0
      inventory_skew: 0.8
      order_size: 0.01
      max_inventory: 0.03
      tick_size: 0.01
```

---

## Related docs

- [`README.md`](../README.md) — full project usage  
- [`docs/ARCHITECTURE.md`](ARCHITECTURE.md) — system design  
- [`docs/DEPLOYMENT.md`](DEPLOYMENT.md) — build and ops  
- [`config/binance_micro.yaml`](../config/binance_micro.yaml) — ready micro preset  
- [`.env.template`](../.env.template) — secrets template  
