#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
if [[ $# != 2 ]]; then echo 'Usage: ./scripts/profile-board.sh PROFILE.g5p WRITER' >&2; exit 2; fi
mkdir -p .build/profile-input
.venv/bin/python tools/profile_pack.py --profile "$1" --writer "$2" --output "$PWD/.build/profile-input/local_habit.hpp"
./scripts/english.sh
./scripts/idf.sh -B ../.build/profile-board -DGLASS5IDE_MOCK_CNN=ON -DGLASS5IDE_PERSONAL_CHECK=ON build
