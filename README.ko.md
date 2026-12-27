# MyoGlyph (마이오글리프)

**From muscle signals to digital text.**

[English](README.md) · [개발](development/README.md) · [연구](research/README.md) · [언어 선택](languages/README.md)

## MyoGlyph를 시작한 이유

**메타 뉴럴밴드를 일반 블루투스 키보드처럼 아이폰과 스마트 TV의 여러 앱에서 쓰고 싶어서 이 프로젝트를 시작했습니다.**

Mac에서는 [Kinesis](https://github.com/callbacked/kinesis), Linux와 Android에서는 [Air Gestures](https://band.896.ro/) 같은 소프트웨어가 밴드의 제스처를 직접 해석할 수 있습니다. 이런 환경에서는 별도의 변환 장치가 필요 없습니다.

그런데 아이폰이나 스마트 TV에서 밴드 전용 앱 없이 여러 앱을 제어하려면, 밴드 신호를 기기가 인식하는 표준 입력으로 바꿔 줄 장치가 필요합니다. **MyoGlyph는 M5Stack StickS3(ESP32-S3)에 이 역할을 맡기는 오픈소스 프로젝트입니다.** 손목 근전도(EMG)와 제스처를 해석해 블루투스 키보드와 마우스가 사용하는 표준 HID 입력으로 변환하는 것이 목표입니다.

**목표 구성** · 수신 기기가 지원하는 블루투스 키보드·마우스 기능을 사용합니다.

![메타 뉴럴밴드의 근전도와 제스처를 MyoGlyph가 설치된 StickS3가 표준 블루투스 HID 입력으로 변환해 아이폰이나 호환 스마트 TV에 전달하는 구성](docs/images/myoglyph-bridge.svg)

예를 들어 책상에 손가락으로 쓴 검색어를 TV에 입력하거나, 손가락을 움직여 아이폰 화면을 스크롤하는 방식입니다. 개인 모델은 Mac에서 학습하고 일상적인 인식은 클라우드 연결 없이 StickS3에서 처리하도록 설계합니다.

> **실물 검증 전 단계입니다.** 지금은 합성 신호로 모델을 학습하고 가상 휴대폰에서 입력을 시험할 수 있습니다. 실물용 밴드 코드는 통신 채널 개설을 확인한 뒤 연결을 닫습니다. 밴드 인증·구독, 실시간 필기 전송, 사람의 필기 인식률과 배터리 사용 시간은 아직 확인하지 못했습니다.

## 기기 없이 첫 글자 입력하기

macOS 또는 Linux에서 Git, Python 3.12와 C++17 컴파일러를 준비하세요. 이미 저장소를 복제했다면 프로젝트 루트에서 세 번째 명령부터 실행하세요.

```sh
git clone https://github.com/incago/myoglyph.git
cd myoglyph
./scripts/english.sh
python3 tools/lab.py recognize --english --mock --writer demo \
  --model .build/fixture/model.g5e --labels 'test-2@3!'
```

마지막 줄의 `preview`에 `test-2@3!`가 표시되는지 확인하세요. 입력한 문자열로 합성 파형을 만들고, 파형에서 추출한 특징을 C++ 모델이 판정합니다. 실제 키는 전송하지 않습니다.

영어 모델은 합성 영어 92개를 모두 맞혔지만, 한글 합성 특징을 직접 넣자 720개 중 468개에도 문자 번호를 반환했습니다. 두 생성기가 일부 채널 패턴을 공유하기 때문입니다. [교차 시험 조건과 재현 방법](research/cross-language.md)에서 언어 선택을 명시적으로 유지하는 이유를 확인할 수 있습니다.

## 무엇을 설치할까요?

| 구성 요소 | 용도 |
| --- | --- |
| [Firmware](languages/README.md) | 기본판은 필기 언어를 선택하지 않은 상태로 시작합니다. 한글 글꼴·두벌식·교정 사전은 한국어판에 포함됩니다. |
| [Studio](tools/trainer/README.md) | Mac에서 한글 필기 모델을 학습합니다. 영어는 명령행에서 학습합니다. |
| [Manager](tools/manager/README.md) | 가상 장치로 설정, USB 모델 전송과 복구를 시험합니다. 모델을 설치해도 실시간 입력이 켜지지 않습니다. |
| [웹 시뮬레이터](simulator/README.md) | 오프라인에서 가상 StickS3와 휴대폰의 입력·잠금·연결 해제를 시험합니다. |

[진행 상황](development/status.md) · [뉴럴밴드 통신 시험](development/band.md) · [한글 입력 엔진](development/hangul.md) · [EMG 구간 분석](research/emg.md) · [구조와 출처](development/design.md) · [핀맵](hardware/README.md) · [실물 검증표](development/device-checks.md) · [Mac 수집과 학습](tools/README.md)

아래 명령은 **저장소의 ./ 폴더**에서 실행합니다.

## 한영 혼합 입력

[영문·숫자·기호 필기 학습](research/english.md)에서 46개 문자 모델 생성과 웹·USB 검사 방법을 확인하세요.

[시뮬레이터에서 한글과 영어 섞어 쓰기](development/multilingual.md)에서 영어 한 단어, 숫자와 Shift, 입력기 전환 확인 방법을 소개합니다.

## Mac 장치 관리

[개인화 모델 적용과 복구](development/personal-runtime.md)에서 USB로 전송한 모델 검사와 합성 필기 재생 절차를 확인합니다.

`./scripts/manager.sh --open`으로 [통합 장치 관리 앱](tools/manager/README.md)을 엽니다. 가상 장치로 시작하며 [양방향 USB 설정·모델 전송](development/usb.md), USB 상태, EMG 파형, 진단 이력, 펌웨어와 개인화 모델을 한 창에서 다룹니다.

## 연결 직후 진단

기기 없이 `./scripts/doctor.sh --demo`로 보고서를 미리 봅니다. G5D1 지원 펌웨어를 설치한 StickS3 연결 후에는 `./scripts/doctor.sh --auto`로 진단합니다. [USB와 파일 검사 안내](development/doctor.md)

## 자동 검증과 기기 없는 실험

[도구를 준비](development/automation.md)한 뒤 `./scripts/verify.sh`로 통합 시험, 가상 장시간 시험, 시뮬레이터, Mac 학습실과 펌웨어 빌드를 실행합니다. 결과는 `.build/sticks3.zip`에 모입니다. GitHub Actions 진입점은 [esp32.yml](.github/workflows/esp32.yml)입니다.

- [개인화 모델 저장과 자동 복구](development/model-bank.md)에서 Mac 파일, 웹 모의 장애와 진단 이미지의 NVS 저장을 확인합니다.
- [BLE 동시 연결 부하 시험](research/ble-load.md)에서 EMG 수신과 키보드·마우스 전송이 겹칠 때 지연과 유실을 비교합니다.
- [장시간 사용과 장애 복구](development/recovery.md)에서 연속 단절과 재연결 후 입력 잠금을 시험합니다.
- [메모리와 유휴 동작](development/resources.md)에서 교정기 크기, 호스트 처리 시간과 화면·배터리 정책을 비교합니다.
- [가상 EMG 착용 실험](research/wear.md)에서 같은 동작의 위치 이동, 채널 간섭, 신호 약화, 접촉 불량, 잡음과 필기 외 동작을 비교합니다.
- [착용 위치 보정과 일상 동작 차단](research/alignment.md)에서 ‘한글’ 두 번으로 추정한 채널 이동량과 보정 전후의 정답·오입력 건수를 확인합니다.
- [문장 단위 한글 교정](research/correction.md)에서 앞뒤 문맥과 조사·어미, 음절 경계, 여러 어절의 오류를 함께 검사합니다.
- [오인식 자모 재학습](research/feedback.md)에서 웹의 수정 기록을 Mac으로 옮기고 새 판정을 검증합니다.
- [실시간 속도 적응과 착용 위치 재보정](research/live-profile.md)에서 세션 중 시간 변화와 재착용에 따른 판정을 비교합니다.
- [개인화 프로필 탑재와 웹 비교](development/profile.md)에서 Mac이 만든 G5P를 웹과 별도 ESP32 진단 이미지에 적용합니다.
- [Mac 학습실의 연속 필기 학습](tools/trainer/README.md#연속-필기-학습)에서 합성 예제 또는 세션 파일로 회차별 개인화 결과를 확인합니다.
- [개인별 필기 습관 학습](research/habits.md)에서 정답이 확인된 자모로 개인 프로필을 만들고 별도 평가 결과를 비교합니다.
- [동일 채널 연속 필기](research/shared.md)는 다음 채널 전환을 관찰해 감쇠 없이 이어진 두 자모의 경계를 추정합니다.
- [AI 자모 경계 검출](research/boundary.md)은 끝부분이 약해지지 않는 합성 동작에서 결정 트리로 추가 경계를 찾습니다.
- [비정형 필기](research/irregular.md)에서 자모 안의 속도 변화와 채널 겹침이 인식에 미치는 영향을 비교합니다.
- [연속 필기 실험](research/continuous.md)에서 가상 밴드의 신호 경계부터 자모 인식, 단어 교정, 전송 전 초안까지 확인할 수 있습니다.
- [미등록 자모 시험](research/models.md#미등록-자모-거부-시험)은 학습 자료에 없는 자모를 받아들이는 비율을 평가합니다.

## 브라우저에서 StickS3 사용하기

**근전도 신호 → 문맥 교정**에서 ‘남은 시잔’과 ‘전통 시잔’의 추천 순위를 비교해 보세요. [오프라인 교정 안내](research/correction.md)에서 띄어쓰기, 개인 단어와 초안 적용 방법을 확인할 수 있습니다.

[웹 시뮬레이터 안내](simulator/README.md)에서 빌드와 사용법을 확인하세요. 이미 빌드한 Mac에서는 `.build/StickS3.html`을 열고 **‘한글’ 입력 시연**을 누르면 됩니다. 파일 하나에 제어기와 합성 진단 모델이 포함됩니다. 실제 기기로 키를 보내지 않습니다.

**확인 후 전송**을 선택하고 입력을 활성화하면 StickS3에 초안이 표시됩니다. 자모나 글자 단위로 고친 뒤 **확정 전송**을 누르세요. [‘학교’를 ‘한글!’로 고치는 예시](development/hangul.md)로 시험할 수 있습니다.

**근전도 신호 → 구간 분석**에서 4초 합성 파형의 잡음 제거 전후와 활동 시작·종료 시각을 비교하세요. 패킷 누락, 포화, 채널 고정과 장시간 활성도 시험할 수 있습니다.

## Mac에서 한글 학습실 열기

Mac에 아래 [학습 환경](#합성-신호-학습과-파형-보기)을 준비했다면 다음 명령으로 SwiftUI 앱을 빌드하고 실행합니다.

```sh
./scripts/trainer.sh --open
```

**예제 세션 2개 만들기 → 학습 시작 → ESP32 가중치 내보내기** 순서로 기본 자모 24개를 시험합니다. 사용자별 세션과 모델은 이 Mac의 `.local/trainer/`에 저장합니다. [한글 학습실 사용법](tools/trainer/README.md)에서 합성 연습, 별도 착용 세션 평가, 실측 전 확인 사항을 볼 수 있습니다.

## CNN과 TCN 비교하기

학습실의 **모델 학습 → 둘 다 비교**에서 같은 세션으로 두 모델을 학습합니다. **모델 보관함**에서 정답률, 채택률, 연산량과 Mac 추론 시간을 비교하고 시뮬레이터용 파일도 저장할 수 있습니다. 터미널에서는 `./scripts/demo.sh --compare`로 합성 평가 120구간을 재현하세요. [모델 구조와 검증 방법](research/models.md)

## 터미널에서 기기 없이 해보기

Mac의 C++17 컴파일러와 Python 3.12로 기본 테스트와 시뮬레이터를 실행합니다. ESP-IDF나 Bluetooth 권한은 필요 없습니다.

```sh
./scripts/test.sh
.build/sim
```

시뮬레이터에 다음 명령을 한 줄씩 입력합니다. 출력은 텍스트로만 표시합니다. Mac의 실제 키보드로 입력하지 않습니다.

```text
connect
mode 1
map index click
arm
index
mode 2
arm
write ㅎㅏㄴㄱㅡㄹ
drop
write ㄱ
quit
```

첫 동작은 마우스 클릭입니다. 이후 두벌식 G K S R M F 위치를 누르고 떼는 12개 리포트가 생깁니다. 마지막 ㄱ은 연결 해제로 차단되어 누적 전송은 7회로 유지됩니다. 즉시 전송에서는 수신 기기의 두벌식 입력기가 한글을 조합합니다. 초안은 StickS3에서도 조합합니다. 모드 번호는 대기 0, 제스처 1, 필기 2, 수집 3, 디버그 4, 키 시험 5입니다.

## 합성 신호 학습과 파형 보기

이번 Mac에는 아래 가상 환경을 구성했습니다. 새 환경은 처음 두 명령으로 준비합니다. 센서 연동 없이 학습만 할 때는 잠금 파일 대신 `tools/requirements.txt`를 써도 됩니다.

```sh
python3.12 -m venv .venv
.venv/bin/python -m pip install -r tools/macos-py312.lock
./scripts/demo.sh
```

마지막에 출력된 `.build/mock.XXXXXX/signals.html`을 브라우저에서 열어 자모별 파형을 비교합니다. 계정이나 서버가 필요 없습니다. 데이터는 설명을 위한 인공 패턴입니다.

## ESP32-S3 펌웨어 빌드

처음 설치할 때 Git, Xcode Command Line Tools, 네트워크와 Python 3.12가 필요합니다. `python3 --version`으로 3.12를 확인하세요. SDK와 라이브러리에 수 GB가 필요합니다. 같은 Mac에 이미 설치했다면 첫 번째 명령은 생략할 수 있습니다.

```sh
./scripts/setup-idf.sh
./scripts/firmware.sh base
./scripts/firmware.sh ko
./scripts/diagnostic.sh
```

| 빌드 | 앱 이미지 | 용도 |
| --- | --- | --- |
| 한국어 선택판 | `.build/ko/myoglyph.bin` | 한글 글꼴·교정 예제, 두벌식 키 시험 |
| 기본판 | `firmware/build/myoglyph.bin` | 화면, 버튼, 수동 HID 시험, 밴드 탐색·GATT·L2CAP 채널 진단 |
| 합성 진단 | `.build/diagnostic/myoglyph.bin` | 일반 기능에 부팅 시 DataX·EMG 구간 검사와 CNN·TCN의 동일 INT8 예제 연산, 연속 신호에서 ‘한글’ 조합 검사를 추가. 결과는 Writing 화면과 로그에만 표시 |

세 빌드는 부트로더와 파티션 테이블도 각각 생성합니다. 처음 기기에 설치할 때는 [실물 검증표](development/device-checks.md)를 확인하세요. 설치 스크립트와 빌드는 플래시를 쓰지 않습니다.

## 각 폴더의 역할

| 경로 | 책임 |
| --- | --- |
| [firmware/main](firmware/main/) | 앱 초기화, 버튼, 모드, 상태 전달 |
| [firmware/components](firmware/components/) | 하드웨어, BLE, 입력 제어, EMG와 추론 모듈 |
| [simulator](simulator/) | 오프라인 웹 시뮬레이터와 WebAssembly 연결 코드 |
| [tools](tools/) | Mac 모의 입력, 기록, 시각화, 학습, 변환과 비교 |
| [scripts](scripts/) | 개발 환경 설치 및 검증 실행 |
| [firmware/tests](firmware/tests/) · [tests](tests/) | C++ 단위 검사와 Python 도구 검사 |
| [datasets](datasets/) · [models](models/) | 개인 데이터와 가중치의 로컬 보관 위치 |
