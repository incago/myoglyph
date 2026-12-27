#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
if [[ "${1:-}" != --prepared ]]; then ./scripts/demo.sh --fixture; ./scripts/stroke-model.sh; fi
flags=(-std=c++17 -Wall -Wextra -Werror -O1 -g -fno-omit-frame-pointer
       -fsanitize=address,undefined -fno-sanitize-recover=all
       -Ifirmware/components -Itools/simulator -I.build/fixture)
"${CXX:-c++}" "${flags[@]}" firmware/tests/correction.cpp -o .build/correction-san
.build/correction-san
"${CXX:-c++}" "${flags[@]}" tests/model_bank.cpp -o .build/bank-san
.build/bank-san
"${CXX:-c++}" "${flags[@]}" firmware/tests/personal.cpp -o .build/personal-san
./scripts/english.sh --prepared
.build/personal-san .build/fixture/model.g5s .build/fixture/model.g5e
"${CXX:-c++}" "${flags[@]}" tools/model_bank.cpp -o .build/model-bank
python3 tests/model_files.py
"${CXX:-c++}" "${flags[@]}" tests/e2e.cpp -o .build/e2e
python3 tests/feed_fixture.py | .build/e2e
"${CXX:-c++}" "${flags[@]}" tests/wear.cpp -o .build/wear-san
.build/wear-san
"${CXX:-c++}" "${flags[@]}" tests/continuous.cpp -o .build/continuous
.build/continuous
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror -Ifirmware/components -Itools/simulator -I.build/fixture tests/cadence.cpp -o .build/cadence
.build/cadence
.venv/bin/python tools/lab.py recognize --mock --model .build/fixture/model.g5s > .build/stroke-replay.jsonl
grep -q '"preview": "한글"' .build/stroke-replay.jsonl
