#!/usr/bin/env bash
set -euo pipefail
umask 077
root="$(cd "$(dirname "$0")/.." && pwd)"
python="$root/.tools/idf/python_env/idf5.5_py3.12_env/bin/python"
if [[ ! -x "$python" ]]; then python=python3; fi
exec "$python" "$root/tools/doctor.py" "$@"
