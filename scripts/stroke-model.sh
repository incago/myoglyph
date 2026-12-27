#!/usr/bin/env bash
# Generate only synthetic diagnostic assets, never consume personal recordings.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
./scripts/strokes.sh
./scripts/boundary-model.sh
run=$(mktemp -d .build/stroke.XXXXXX)
python=.venv/bin/python
labels=ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ
"$python" tools/lab.py strokes "$run/train.jsonl" --mock --session stroke-A --seed 71 --labels "$labels$labels$labels$labels$labels$labels"
"$python" tools/lab.py strokes "$run/test.jsonl" --mock --session stroke-B --seed 72 --labels "$labels$labels$labels"
"$python" tools/lab.py train --train "$run/train.jsonl" --test "$run/test.jsonl" --strokes --out "$run/model" --arch tcn --min-gap 10 --augment
"${CXX:-c++}" -O2 -std=c++17 -DGLASS5IDE_STROKES -Ifirmware/components -I"$run/model" tools/benchmark/replay.cpp -o "$run/check"
"$run/check" "$run/model/model.g5s" < "$run/model/vectors.txt"
mkdir -p .build/fixture
cp "$run/model/weights.hpp" .build/fixture/stroke_weights.hpp
cp "$run/model/model.g5s" .build/fixture/
"$python" tools/profile_pack.py --fixture
