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

## Controller replay · 2026-12-27

The [regression test](../tests/test_cross_language.py) rebuilds the 230-stroke G5E fixture and sends only the 64 features of each stroke to the [C++ test](../tests/cross_language.cpp). The same 720 Korean samples are reused across the scenarios below. The test uses the shared controller with a virtual band and a memory-only HID sink. It does not feed the 720 samples through a live sensor stream.

At commit `2824a16`, we deliberately submitted G5E result IDs to valid Korean capture requests. The controller accepted a bare integer. IDs 0–23 were valid in both vocabularies, so **255 of 720** attempts changed the Korean draft. This forced routing error tests an API misuse. It does not establish that the normal recognition pipeline mixed models.

| Seed | G5E accepted | Misrouted edits before | Misrouted edits after | Stale edits after switching back | Edits with English selected | Unconfirmed HID reports |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 401 | 156 | 86 | 0 | 0 | 156 | 0 |
| 402 | 154 | 86 | 0 | 0 | 154 | 0 |
| 403 | 158 | 83 | 0 | 0 | 158 | 0 |
| Total | 468 | 255 | 0 | 0 | 468 | 0 |

The [controller](../firmware/components/input_controller/controller.hpp) now requires the model language at capture and review. An English result cannot modify a Korean capture. Switching English → Korean → English invalidates the previous request even if a new English request is active. With English explicitly selected, 468 false accepts still enter the draft. A user who confirms such a draft could transmit unintended text. The classifier and its thresholds are unchanged.

A separate English control session (seed 317) recognized all 46 characters. With the host initially set to Korean, the 26 letters waited for manual confirmation of the English layout. The 20 shared digits and punctuation marks required no layout switch. The virtual sink recorded zero reports before draft confirmation and 92 reports after confirmation, one press and release per character.

An additional stream test sends two synthetic `a` strokes as DataX packets. When the detector reports the start of the first stroke, the test switches to Korean and back to English in the same simulated millisecond. The first stroke is discarded before classification. The second produces one `a` in the draft and no HID output.

Run `./scripts/test.sh` to build and run the test. To repeat only the controller replay after building, run `.venv/bin/python tests/test_cross_language.py`. The historical column records the original fault injection. The current test verifies the corrected behavior.

## Next test

For human evaluation, record both scripts from the same consenting writer on separate days, reserve a session after refitting, and measure cross-language acceptance alongside correct, incorrect and rejected in-language inputs. Keep radio output disabled during replay.
