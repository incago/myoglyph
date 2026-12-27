#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -f .build/fixture/stroke_weights.hpp ]]; then ./scripts/stroke-model.sh; fi
if [[ ! -f .build/fixture/boundary_weights.hpp ]]; then ./scripts/boundary-model.sh; fi
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -Ifirmware/components -Itools/simulator -I.build/fixture tests/soak.cpp -o .build/soak
.build/soak
