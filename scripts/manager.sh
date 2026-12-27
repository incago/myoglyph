#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
app="$PWD/.build/MyoGlyph Manager.app"
mkdir -p "$app/Contents/MacOS" .build/swift-cache
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Ifirmware/components tools/simulator/usb.cpp -o .build/manager-usb
if [[ "${1:-}" == --smoke ]]; then ./scripts/english.sh; fi
python3 - "$app" <<'PY'
import plistlib,sys
from pathlib import Path
info=dict(CFBundleIdentifier='dev.glass5ide.manager',CFBundleName='MyoGlyph Manager',
          CFBundleDisplayName='MyoGlyph Manager',CFBundleExecutable='Manager',CFBundlePackageType='APPL',
          CFBundleShortVersionString='1.0',CFBundleVersion='1',LSMinimumSystemVersion='14.0',
          NSBluetoothAlwaysUsageDescription='기존에 등록한 본인 밴드의 근전도 파형을 확인합니다.',
          ManagerWorkspace=str(Path.cwd()))
with (Path(sys.argv[1])/'Contents/Info.plist').open('wb') as f:
    plistlib.dump(info,f)
PY
swiftc -swift-version 5 -target "$(uname -m)-apple-macosx14.0" -parse-as-library \
    -module-cache-path .build/swift-cache tools/manager/*.swift -o "$app/Contents/MacOS/Manager"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
echo "$app"
case "${1:-}" in
    --open) open "$app";;
    --smoke) "$app/Contents/MacOS/Manager" --smoke;;
    "") ;;
    *) echo 'Usage: ./scripts/manager.sh [--open|--smoke]' >&2; exit 2;;
esac
