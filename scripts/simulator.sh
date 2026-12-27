#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${WASI_SDK_PATH:-"$PWD/.tools/wasi-sdk-27"}
if [[ ! -x "$sdk/bin/clang++" ]]; then
    echo "Run ./scripts/setup-wasm.sh or set WASI_SDK_PATH" >&2
    exit 1
fi
if [[ ! -f .build/fixture/tcn.g5m || ! -f .build/fixture/weights.hpp || ! -f .build/fixture/model.g5m || ! -f .build/fixture/test.jsonl ]]; then
    ./scripts/demo.sh --fixture
fi
if [[ ! -f .build/fixture/stroke_weights.hpp || ! -f .build/fixture/habit_samples.hpp || ! -f .build/fixture/habit_demo.hpp ]]; then ./scripts/stroke-model.sh; fi
if [[ ! -f .build/fixture/boundary_weights.hpp ]]; then ./scripts/boundary-model.sh; fi
./scripts/english.sh
"$sdk/bin/clang++" -std=c++17 -Oz -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
    -mexec-model=reactor -Wl,--strip-all -Ifirmware/components -I.build/fixture \
    simulator/bridge.cpp -o .build/simulator.wasm
python3 simulator/package.py
