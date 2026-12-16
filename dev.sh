#!/usr/bin/env bash
set -euo pipefail
python3 "${BASH_SOURCE[0]%/*}/workspace.py" > /dev/null
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"; BUILD_ENV="${OPENSAGETV_VIBE_BUILD_ENV_ROOT:-$ROOT/../opensagetv-vibe-build-env}"
exec bash "$BUILD_ENV/scripts/component-dev.sh" "$ROOT" "${1:-help}" "${@:2}"
