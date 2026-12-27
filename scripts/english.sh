#!/usr/bin/env bash
# Rebuild only from fresh synthetic sessions. No path to a user-selected model.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 077
mkdir -p .build/fixture
if [[ ${1:-} != --prepared ]]; then ./scripts/strokes.sh; fi
python=python3
if [[ -x .venv/bin/python ]]; then python=.venv/bin/python; fi
run=$(mktemp -d .build/latin.XXXXXX)
"$python" tools/lab.py strokes --english --mock --writer demo --session train-en --repeat 5 --seed 1 "$run/train.jsonl"
"$python" tools/lab.py strokes --english --mock --writer demo --session test-en --repeat 2 --seed 84 "$run/test.jsonl"
"$python" tools/lab.py train-english --writer demo --train "$run/train.jsonl" --test "$run/test.jsonl" --out "$run/model.g5e" > "$run/report.json"
"$python" - "$run" <<'PY'
import json,sys
from pathlib import Path
folder=Path(sys.argv[1])
report=json.loads((folder/'report.json').read_text())
data=(folder/'model.g5e').read_bytes()
if data[:4]!=b'G5E1' or data[8:10]!=b'\x01\x2e' or report['counts'].get('correct',0)<90:
    raise SystemExit('English fixture regression')
print('G5E1 · synthetic only',report['counts'],len(data),'bytes')
header='inline constexpr unsigned char englishFixture[]={'+','.join(map(str,data))+'};\n'
(folder/'english_fixture.hpp').write_text(header)
PY
"$python" tools/lab.py strokes --english --mock --writer demo --session replay-en --seed 317 "$run/english.jsonl"
cp "$run/english.jsonl" .build/fixture/
cp "$run/model.g5e" .build/fixture/model.g5e
cp "$run/english_fixture.hpp" .build/fixture/
