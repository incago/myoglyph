#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ ! -x .venv/bin/python ]]; then
    echo 'Prepare .venv first. See tools/trainer/README.md.' >&2
    exit 1
fi
app="$PWD/.build/MyoGlyph Studio.app"
mkdir -p "$app/Contents/MacOS" .build/swift-cache
.venv/bin/python - "$app" <<'PY'
import plistlib,sys
from pathlib import Path
info=dict(CFBundleIdentifier='dev.glass5ide.hangultrainer',CFBundleName='MyoGlyph Studio',
          CFBundleDisplayName='MyoGlyph Studio',CFBundleExecutable='Trainer',CFBundlePackageType='APPL',
          CFBundleShortVersionString='1.0',CFBundleVersion='1',LSMinimumSystemVersion='14.0',
          NSBluetoothAlwaysUsageDescription='등록한 본인 밴드에서 필기 학습용 근전도 신호를 수집합니다.',
          TrainerWorkspace=str(Path.cwd()))
with (Path(sys.argv[1])/'Contents/Info.plist').open('wb') as f:
    plistlib.dump(info,f)
PY
swiftc -swift-version 5 -target "$(uname -m)-apple-macosx14.0" -parse-as-library \
    -module-cache-path .build/swift-cache tools/trainer/*.swift -o "$app/Contents/MacOS/Trainer"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
echo "$app"
case "${1:-}" in
    --open) open "$app";;
    --smoke)
        .venv/bin/python tests/feedback.py --mac
        "$app/Contents/MacOS/Trainer" --smoke;;
    "") ;;
    *) echo 'Usage: ./scripts/trainer.sh [--open|--smoke]' >&2; exit 2;;
esac
