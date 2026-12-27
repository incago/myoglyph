# Choose language support

[Home](../README.md) · [Build prerequisites](../development/README.md)

Start with the base firmware. No handwriting weights, dictionary, Korean keyboard mapping or Korean font are preinstalled. The key test sends six number-row positions only after manual arming. The host layout determines the displayed characters.

| Choice | Local build | What changes |
| --- | --- | --- |
| Base | `./scripts/firmware.sh base` | .build/myoglyph-base.zip. No selected writing language at startup. |
| Korean (optional) | `./scripts/firmware.sh ko` | .build/myoglyph-ko.zip. Adds efontKR, two-set mapping, Korean corrections and an offline mixed-language exercise. |
| English letters, digits and punctuation | Use base and train a G5E model below | No separate font image required. Shift controls uppercase. |

In MyoGlyph Manager, open **펌웨어** (Firmware), choose **Base** or **한국어 · KO**, then **빌드 및 검사** (build and verify). Changing the edition clears the previous confirmation. The **Research** option includes synthetic diagnostics.

The Korean option is a separately built firmware image. Fonts and the dictionary cannot be installed over USB at runtime yet. Firmware selection does not erase models already stored in NVS. Neither image bundles personal weights. Never use the research diagnostic image to provision a base device.

## Optional models

1. Choose an input vocabulary. For English, run `./scripts/english.sh` to try a local synthetic G5E model. For Korean use [Studio](../tools/trainer/README.md) for G5M or G5S. Do not mix synthetic and recorded data.
2. To train English with separate synthetic sessions, run the following once in a new workspace.

```sh
mkdir -p .local
python3 tools/lab.py strokes --english --mock --writer demo --session A --repeat 5 --seed 1 .local/train.jsonl
python3 tools/lab.py strokes --english --mock --writer demo --session B --repeat 2 --seed 84 .local/test.jsonl
python3 tools/lab.py train-english --writer demo --train .local/train.jsonl --test .local/test.jsonl --out .local/demo.g5e
```

3. On Mac run `./scripts/manager.sh --open`. In USB select the virtual device, then **영문·숫자·기호 G5E · 합성** (English synthetic). Use **모델 선택 및 전송** (upload) with .build/fixture/model.g5e and **정답 기록으로 인식 검사** (evaluate) with .build/fixture/english.jsonl. Real recordings require a different storage area.

USB installs and evaluates models. It does not connect a live band to HID. More languages require a vocabulary, editor, host layout mapping and validation. Japanese is not currently available.
