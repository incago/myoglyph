#!/usr/bin/env bash
# No device, radio, enrollment, flash or monitor steps.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
mkdir -p .build
case "${1:-all}" in
    host)
        ./scripts/test.sh
        ./scripts/integration.sh
        .venv/bin/python tools/benchmark/habit_report.py
        ./scripts/calibrate.sh
        ./scripts/soak.sh
        ./scripts/simulator.sh
        node simulator/core-test.cjs
        node simulator/sentence-test.cjs
        node simulator/joined-test.cjs
        node simulator/boundary-test.cjs
        .venv/bin/python tools/lab.py stress --repeat 4 > .build/wear-report.json
        node simulator/wear-test.cjs
        node simulator/browser-test.cjs
        .venv/bin/python tests/feedback.py
        node tests/habits-browser.cjs
        ;;
    firmware)
        ./scripts/firmware.sh base
        ./scripts/firmware.sh ko
        ./scripts/diagnostic.sh
        python3 tools/ci/package.py --check
        ;;
    mac)
        if [[ ! -x .build/strokes || ! -f .build/fixture/model.g5s ]]; then ./scripts/stroke-model.sh; fi
        ./scripts/trainer.sh --smoke
        ./scripts/manager.sh --smoke
        ;;
    all)
        ./scripts/verify.sh host
        if [[ "$(uname -s)" == Darwin ]]; then ./scripts/verify.sh mac; fi
        ./scripts/verify.sh firmware
        python3 tools/ci/package.py
        ;;
    *) echo "Usage: ./scripts/verify.sh [host|firmware|mac|all]" >&2; exit 2 ;;
esac
