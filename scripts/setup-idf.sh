#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")/.."
export IDF_TOOLS_PATH="$PWD/.tools/idf"
export IDF_PATH="$PWD/.tools/esp-idf"
export PIP_CACHE_DIR="$PWD/.tools/pip"
python3 -c 'import sys; assert sys.version_info[:2] == (3,12), "Select Python 3.12 for ESP-IDF"'
mkdir -p .tools
if [[ ! -d "$IDF_PATH" ]]; then
    git clone --depth 1 --branch v5.5.4 https://github.com/espressif/esp-idf.git "$IDF_PATH"
fi
cd "$IDF_PATH"
test "$(git rev-parse HEAD)" = 735507283d5b2f9fb363a1901172dbd9e847945d || { echo "Expected ESP-IDF v5.5.4" >&2; exit 1; }
git submodule update --init --depth 1 --jobs 4
python3 tools/idf_tools.py install cmake ninja
./install.sh esp32s3
cd "$IDF_PATH/../.."
for pair in M5Unified:9aac9ffe76ad186583d9a155dc45bb98e551976c M5GFX:7b6f7d104c910a924e679af249334c17f8d132c3; do
    name=${pair%:*}
    rev=${pair#*:}
    dir=".tools/refs/$name"
    if [[ ! -d "$dir" ]]; then
        git init -q "$dir"
        git -C "$dir" fetch --depth=1 "https://github.com/m5stack/$name.git" "$rev"
        git -C "$dir" checkout --detach "$rev"
    fi
    test "$(git -C "$dir" rev-parse HEAD)" = "$rev" || { echo "Check $name version" >&2; exit 1; }
done
