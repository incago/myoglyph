#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .build/fixture
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -Ifirmware/components -Itools/simulator \
    tools/benchmark/fit_boundary.cpp -o .build/fit-boundary
.build/fit-boundary > .build/fixture/boundary_weights.tmp
mv .build/fixture/boundary_weights.tmp .build/fixture/boundary_weights.hpp
