#!/usr/bin/env bash
# Three independent sessions. Use different unknown jamo in validation and test.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
mkdir -p .build
run=$(mktemp -d .build/calibration.XXXXXX)
python=.venv/bin/python
"$python" tools/lab.py mock "$run/train.jsonl" --session wear-A --seed 101 --labels ㅎㅏㄴㄱㅡㄹ --repeat 12
"$python" tools/lab.py mock "$run/validation.jsonl" --session wear-B --seed 102 --labels ㅎㅏㄴㄱㅡㄹㅂㅈㅍㅑㅜㅣ --repeat 8
for seed in 103 104 105 106; do
    "$python" tools/lab.py mock "$run/test-$seed.jsonl" --session "wear-$seed" --seed "$seed" --labels ㅎㅏㄴㄱㅡㄹㅁㅅㅊㅕㅗㅠ --repeat 8
done
"$python" tools/lab.py train --arch tcn --augment --train "$run/train.jsonl" --calibrate "$run/validation.jsonl" --test "$run"/test-*.jsonl --out "$run/model"
"${CXX:-c++}" -O2 -std=c++17 -Ifirmware/components -I"$run/model" tools/benchmark/replay.cpp -o "$run/check"
"$run/check" "$run/model/model.g5m" < "$run/model/vectors.txt"
"$python" - "$run/model/evaluation.json" <<'PYTHON'
import json
import sys
from pathlib import Path
report=json.loads(Path(sys.argv[1]).read_text())
unknown=report['unknown_test']
if (report['eval_windows']!=384 or unknown['total']!=192 or report['int8_top1']<.95
        or unknown['false_accept_rate']>.05 or report['stress_top1']<.8):
    raise SystemExit("Synthetic recognition regression")
print('PASS  independent calibration, unknown accepted',unknown['accepted'],'of',unknown['total'])
PYTHON
echo "$run/model/evaluation.json"
