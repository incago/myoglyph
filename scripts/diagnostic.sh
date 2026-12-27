#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
# Generate a new synthetic fixture, never consume a user-selected training file.
./scripts/demo.sh --fixture
./scripts/stroke-model.sh
./scripts/english.sh --prepared
./scripts/idf.sh -B ../.build/diagnostic -DGLASS5IDE_MOCK_CNN=ON build
