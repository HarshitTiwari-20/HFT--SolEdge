#!/usr/bin/env bash
# Copy one venue's keys into HFT_* for the next shell session / command.
#
# Usage:
#   source scripts/use_venue.sh binance_testnet
#   source scripts/use_venue.sh binance_mainnet
#   source scripts/use_venue.sh coinbase_sandbox
#   source scripts/use_venue.sh coinbase_mainnet
#   ./build/bin/hft_live --config config/binance_testnet.yaml

set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ENV_FILE="${ROOT}/.env"

if [[ ! -f "$ENV_FILE" ]]; then
  echo "Missing $ENV_FILE — copy from .env.template first" >&2
  return 1 2>/dev/null || exit 1
fi

# shellcheck disable=SC1090
set -a
# shellcheck source=/dev/null
source "$ENV_FILE"
set +a

venue="${1:-}"
if [[ -z "$venue" ]]; then
  echo "Usage: source scripts/use_venue.sh <binance_testnet|binance_mainnet|coinbase_sandbox|coinbase_mainnet>" >&2
  return 1 2>/dev/null || exit 1
fi

case "$venue" in
  binance_testnet)
    export HFT_API_KEY="${BINANCE_TESTNET_API_KEY:-}"
    export HFT_API_SECRET="${BINANCE_TESTNET_API_SECRET:-}"
    unset HFT_API_PASSPHRASE COINBASE_PASSPHRASE 2>/dev/null || true
    echo "Active: Binance TESTNET (HFT_API_KEY set=$([ -n \"$HFT_API_KEY\" ] && echo yes || echo NO))"
    ;;
  binance_mainnet)
    export HFT_API_KEY="${BINANCE_MAINNET_API_KEY:-}"
    export HFT_API_SECRET="${BINANCE_MAINNET_API_SECRET:-}"
    unset HFT_API_PASSPHRASE COINBASE_PASSPHRASE 2>/dev/null || true
    echo "Active: Binance MAINNET (HFT_API_KEY set=$([ -n \"$HFT_API_KEY\" ] && echo yes || echo NO))"
    ;;
  coinbase_sandbox)
    export HFT_API_KEY="${COINBASE_SANDBOX_API_KEY:-}"
    export HFT_API_SECRET="${COINBASE_SANDBOX_API_SECRET:-}"
    export HFT_API_PASSPHRASE="${COINBASE_SANDBOX_PASSPHRASE:-}"
    export COINBASE_PASSPHRASE="${COINBASE_SANDBOX_PASSPHRASE:-}"
    echo "Active: Coinbase SANDBOX (HFT_API_KEY set=$([ -n \"$HFT_API_KEY\" ] && echo yes || echo NO))"
    ;;
  coinbase_mainnet)
    export HFT_API_KEY="${COINBASE_MAINNET_API_KEY:-}"
    export HFT_API_SECRET="${COINBASE_MAINNET_API_SECRET:-}"
    export HFT_API_PASSPHRASE="${COINBASE_MAINNET_PASSPHRASE:-}"
    export COINBASE_PASSPHRASE="${COINBASE_MAINNET_PASSPHRASE:-}"
    echo "Active: Coinbase MAINNET (HFT_API_KEY set=$([ -n \"$HFT_API_KEY\" ] && echo yes || echo NO))"
    ;;
  *)
    echo "Unknown venue: $venue" >&2
    return 1 2>/dev/null || exit 1
    ;;
esac
