# Can the English classifier reject Korean strokes?

**Synthetic feature replay, 2026-12-27.** We asked whether a valid G5E prediction alone could justify switching to English. The expected behavior for this test was rejection of every out-of-language sample.

The [generator](../firmware/components/diagnostics/stroke_fixture.hpp) encodes a stroke as two successive bursts across eight channels. Korean uses pattern IDs 0–23. English class i uses (17i + 9) mod 56. Twenty of the 24 Korean patterns also occur in English. The labels differ even when the underlying channel order is identical.

We trained the standard English demo model on 230 synthetic strokes (seed 1). Its separate English evaluation (seed 84) scored 92/92. We then generated three new Korean sessions with 10 repetitions of each basic jamo per session. We passed the 64 extracted features directly to the [C++ English classifier](../firmware/components/inference_engine/latin.hpp), bypassing language selection, the editor and HID. Any nonnegative class ID counted as accepted.

| Korean seed | Accepted, shared pattern | Rejected, shared pattern | Accepted, distinct pattern | Rejected, distinct pattern |
| --- | ---: | ---: | ---: | ---: |
| 401 | 156 | 44 | 0 | 40 |
| 402 | 154 | 46 | 0 | 40 |
| 403 | 158 | 42 | 0 | 40 |
| Total | 468 | 132 | 0 | 120 |

G5E accepted 78% of the 600 shared-pattern samples and none of the 120 distinct-pattern samples. Overall acceptance was 65%. This is a counterexample to using classifier acceptance alone as a language detector. The overlap comes from the synthetic generator. It says nothing about how often a wearer would trigger a wrong key. No text was sent.

## Reproduce

Use Python 3.12 and a C++17 compiler from the repository root. The first command refreshes the local synthetic G5E fixture. Each output key is a pair of booleans (shared pattern, accepted).

```sh
./scripts/english.sh
PYTHONPATH=tools python3 - <<'PY'
from collections import Counter
from pathlib import Path
import subprocess, sys, tempfile
from emg_recorder.session import ALPHABET
from emg_recorder.strokes import ENGLISH, read_strokes

pairs = {(17*i+9)%56: c for i,c in enumerate(ENGLISH)}
with tempfile.TemporaryDirectory(dir='.build') as tmp:
    for seed in (401, 402, 403):
        path = Path(tmp)/str(seed)
        subprocess.run([sys.executable, 'tools/lab.py', 'strokes', '--mock',
                        '--writer', 'demo', '--session', 'ko-'+str(seed),
                        '--labels', ''.join(ALPHABET), '--repeat', '10',
                        '--seed', str(seed), str(path)], check=True, stdout=subprocess.DEVNULL)
        rows = list(read_strokes(path))
        data = ''.join(' '.join(map(str,x))+'\n' for _,x in rows)
        ids = subprocess.check_output(['.build/strokes', 'english-mock',
            '.build/fixture/model.g5e', '--evaluate'], input=data, text=True).split()
        print(seed, Counter((ALPHABET.index(r['label']) in pairs, int(i)>=0)
                           for (r,_),i in zip(rows, ids, strict=True)))
PY
```

## Next test

Keep language selection explicit. Replay the same samples through the input controller, switch languages during capture and verify that stale results never reach the virtual host. For human evaluation, record both scripts from the same consenting writer on separate days, reserve a session after refitting, and measure cross-language acceptance alongside correct, incorrect and rejected in-language inputs.
