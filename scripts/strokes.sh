#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .build
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -Ifirmware/components tools/benchmark/strokes.cpp -o .build/strokes
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -Ifirmware/components tools/benchmark/wear.cpp -o .build/wear
