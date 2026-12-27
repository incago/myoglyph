#!/usr/bin/env bash
set -eo pipefail
cd "$(dirname "$0")/.."
export IDF_TOOLS_PATH="$PWD/.tools/idf"
export IDF_PATH="$PWD/.tools/esp-idf"
export IDF_COMPONENT_MANAGER=0
export IDF_TARGET=esp32s3
export PATH="$IDF_TOOLS_PATH/python_env/idf5.5_py3.12_env/bin:$PATH"
. "$IDF_PATH/export.sh" >/dev/null
cd firmware
exec idf.py "$@"
