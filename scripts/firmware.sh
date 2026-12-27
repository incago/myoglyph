#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
case "${1:-base}" in
    base) ./scripts/idf.sh -DMYOGLYPH_KO=OFF -DGLASS5IDE_MOCK_CNN=OFF build ;;
    ko) ./scripts/idf.sh -B ../.build/ko -DMYOGLYPH_KO=ON -DGLASS5IDE_MOCK_CNN=OFF build ;;
    *) echo 'Usage: ./scripts/firmware.sh [base|ko]' >&2; exit 2 ;;
esac
python3 tools/ci/package.py --edition "${1:-base}"
