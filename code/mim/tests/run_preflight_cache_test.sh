#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cache_test_dir="$(mktemp -d)"
case "$cache_test_dir" in "${TMPDIR:-/tmp}"/tmp.*) ;; *) echo 'Unexpected scratch root' >&2; exit 2;; esac
trap 'rm -rf -- "$cache_test_dir"' EXIT
g++ -std=c++17 -O1 -pthread "$ROOT/code/mim/tests/hardware_preflight_cache_test.cpp" -o "$cache_test_dir/cache-test"
"$cache_test_dir/cache-test" "$cache_test_dir/state"
