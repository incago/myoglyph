# Development

[Home](../README.md) · [Language choices](../languages/README.md) · [Research](../research/README.md)

## Build MyoGlyph Firmware

On macOS or Linux, use Python 3.12, Git and a C++17 compiler. Run from the project root. The first command downloads the pinned ESP-IDF and M5 dependencies.

```sh
./scripts/setup-idf.sh
./scripts/firmware.sh base
```

This creates `.build/myoglyph-base.zip` locally. The build never flashes a device. See [language choices](../languages/README.md) for the optional Korean configuration. Do not flash diagnostic builds as a default installation.

## Implementation and verification

| Area | Code | Verification |
| --- | --- | --- |
| Board, display and radio | [Main loop](../firmware/main/main.cpp), [drivers](../firmware/components/hardware/), [HID](../firmware/components/bluetooth_hid/) | [Board notes](../hardware/README.md), [device checklist](device-checks.md) |
| Editing and recognition | [Controller](../firmware/components/input_controller/), [input languages](../firmware/components/text_input/), [inference](../firmware/components/inference_engine/) | [C++ tests](../firmware/tests/), [integration tests](../tests/) |
| Training and device management | [Studio](../tools/trainer/), [CLI](../tools/lab.py), [Manager](../tools/manager/) | [USB protocol](usb.md), [recovery](personal-runtime.md) |

For host tests create a Python 3.12 virtual environment in .venv, install tools/requirements.txt and run `./scripts/test.sh`. The [automation guide](automation.md) covers browser and macOS prerequisites. Run `./scripts/verify.sh host`, `./scripts/verify.sh mac` (macOS only) and `./scripts/verify.sh firmware` for the full suite.

Hardware acceptance is pending. In particular a stored model passing USB evaluation does not enable live typing.

## Detailed notes in Korean

- [StickS3 자동 빌드와 통합 검사](automation.md)
- [뉴럴밴드 통신 모듈](band.md)
- [동작 구조와 근거](design.md)
- [실물 검증표](device-checks.md)
- [StickS3 연결 직후 자동 진단](doctor.md)
- [한글 입력 엔진](hangul.md)
- [개인화 모델 저장과 자동 복구](model-bank.md)
- [한영 혼합 입력](multilingual.md)
- [개인화 필기 모델 적용과 자동 복구](personal-runtime.md)
- [Mac 개인화 프로필을 웹과 StickS3에서 비교하기](profile.md)
- [장시간 사용과 장애 복구](recovery.md)
- [StickS3 메모리와 유휴 동작](resources.md)
- [진행 상황 · 하드웨어 수령 전](status.md)
- [StickS3 양방향 USB 관리](usb.md)
