#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
mkdir -p .build
run=$(mktemp -d .build/mock.XXXXXX)
python=.venv/bin/python
repeat=1
if [[ "${1:-}" == "--compare" ]]; then repeat=5; fi
"$python" tools/lab.py mock "$run/train.jsonl" --session wear-A --seed 1 --repeat 3
"$python" tools/lab.py mock "$run/test.jsonl" --session wear-B --seed 2 --repeat "$repeat"

train_model() {
    local arch=$1 out=$2
    shift 2
    "$python" tools/lab.py train --arch "$arch" --train "$run/train.jsonl" --test "$run/test.jsonl" --out "$out" "$@"
    "${CXX:-c++}" -O2 -std=c++17 -Ifirmware/components -I"$out" tools/benchmark/replay.cpp -o "$run/check"
    "$run/check" "$out/model.g5m" < "$out/vectors.txt"
}
if [[ "${1:-}" == "--compare" || "${1:-}" == "--fixture" ]]; then
    train_model cnn "$run/model" --augment --min-gap 10
    train_model tcn "$run/tcn" --augment --min-gap 10
else
    train_model cnn "$run/model"
fi
"$python" tools/lab.py view "$run/test.jsonl" "$run/signals.html"
echo "$run/signals.html"
if [[ "${1:-}" == "--fixture" ]]; then
    # Both diagnostic models must agree on this same non-rejected window.
    cmp <(head -1 "$run/model/vectors.txt") <(head -1 "$run/tcn/vectors.txt")
    grep -qv '^-' <(head -1 "$run/model/vectors.txt")
    mkdir -p .build/fixture
    cp "$run/model/weights.hpp" "$run/model/model.g5m" "$run/test.jsonl" .build/fixture/
    cp "$run/tcn/weights.hpp" .build/fixture/tcn.hpp
    cp "$run/tcn/model.g5m" .build/fixture/tcn.g5m
    awk 'NR==1 {print "inline constexpr int expected_id=" $1 ";"; printf "inline constexpr bridge::Features sample={"; for(i=2;i<=NF;i++) printf "%d,",$i; print "};";exit}' "$run/model/vectors.txt" > .build/fixture/fixture.hpp
fi
