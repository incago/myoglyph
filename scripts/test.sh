#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .build
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -Ifirmware/components tools/simulator/usb.cpp -o .build/manager-usb
flags=(-std=c++17 -Wall -Wextra -Werror -Ifirmware/components)
"${CXX:-c++}" "${flags[@]}" -DMYOGLYPH_BASE firmware/tests/base.cpp -o .build/base
.build/base
"${CXX:-c++}" "${flags[@]}" -O2 -Itools/simulator firmware/tests/personal.cpp -o .build/personal
.build/personal
"${CXX:-c++}" "${flags[@]}" firmware/tests/core.cpp -o .build/core
.build/core
"${CXX:-c++}" "${flags[@]}" firmware/tests/recovery.cpp -o .build/recovery
.build/recovery
"${CXX:-c++}" "${flags[@]}" -O2 -Itools/simulator tests/ble_load.cpp -o .build/ble-load
.build/ble-load
"${CXX:-c++}" "${flags[@]}" firmware/tests/band.cpp -o .build/band
.build/band
"${CXX:-c++}" "${flags[@]}" firmware/tests/continuous_gesture.cpp -o .build/continuous-gesture
.build/continuous-gesture
"${CXX:-c++}" "${flags[@]}" -O2 tools/benchmark/gesture_gate.cpp -o .build/gesture-gate
"${CXX:-c++}" "${flags[@]}" -Itools/simulator firmware/tests/emg.cpp -o .build/emg-test
.build/emg-test
"${CXX:-c++}" "${flags[@]}" -O2 tools/benchmark/segment.cpp -o .build/segment
"${CXX:-c++}" "${flags[@]}" firmware/tests/hangul.cpp -o .build/hangul
.build/hangul
"${CXX:-c++}" "${flags[@]}" firmware/tests/correction.cpp -o .build/correction
.build/correction
"${CXX:-c++}" "${flags[@]}" -O2 tools/benchmark/resources.cpp -o .build/resources
.build/resources
"${CXX:-c++}" "${flags[@]}" tools/simulator/main.cpp -o .build/sim
printf 'connect\nmode 2\narm\nwrite ㅎㅏㄴㄱㅡㄹ\ndrop\nwrite ㄱ\n' | .build/sim > .build/replay.txt
grep -q 'LOCKED | band off | hid on | sent 6$' .build/replay.txt
printf 'connect\nmode 2\narm\ndraft ㅎㅏㄱㄱㅛ\nerase\nundo\ndraft ㄴㄱㅡㄹ!\ncommit\nwrite 한글\n' | .build/sim > .build/hangul-replay.txt
grep -q '^DRAFT 학교$' .build/hangul-replay.txt
grep -q '^DRAFT 한글!$' .build/hangul-replay.txt
grep -q 'sent 13$' .build/hangul-replay.txt
./scripts/strokes.sh
"${CXX:-c++}" "${flags[@]}" -Itools/simulator tests/cross_language.cpp -o .build/cross-language
python=python3
if [[ -x .venv/bin/python ]]; then python=.venv/bin/python; fi
"$python" -m unittest discover -s tests -v
