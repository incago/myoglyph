#!/usr/bin/env bash
set -euo pipefail
umask 077
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$root/.local/model-bank" "$root/.build"
bin=$(mktemp "$root/.build/bank.XXXXXX")
trap 'rm -f "$bin"' EXIT
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -I"$root/firmware/components" "$root/tools/model_bank.cpp" -o "$bin"
"$bin" "$root/.local/model-bank" "$@" || {
    code=$?
    case "$code" in
        2) echo 'Usage: scripts/model-bank.sh WRITER g5m|g5s mock|real status|install|export [FILE]' >&2 ;;
        3) echo 'Storage busy or I/O error' >&2 ;;
        4) echo 'Cannot install input model' >&2 ;;
        5) echo 'No valid saved model' >&2 ;;
        6) echo 'Cannot create output. Choose a new file.' >&2 ;;
    esac
    exit "$code"
}
