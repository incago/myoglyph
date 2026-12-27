# 진행 상황 · 하드웨어 수령 전

## 다음 대화에서 이어갈 작업 · 2026-12-27

**목표**는 Meta Neural Band의 제스처와 필기를 StickS3에서 해석해 iPhone·호환 스마트 TV에 표준 Bluetooth HID로 보내는 것이다. Mac은 학습과 설정에 쓴다. [주요 설계 결정](design.md#주요-설계-결정)을 참고한다.

**현재 경계**는 실물 밴드 수신이다. [채널 진단](../firmware/components/hardware/band_probe.c)은 CoC 개설을 시험한 뒤 연결을 닫는다. 보드의 Gesture는 매핑 편집, Writing은 기본판 입력 차단 또는 한국어판 화면 연습까지다. 밴드 인증·구독부터 실제 HID까지 이어지는 경로와 실물 측정 결과는 아직 없다.

### P0~P2 호스트 검증과 P3~P8 공개 자료 평가 완료

- **P0 완료** · [보드](../firmware/main/main.cpp)와 [웹](../simulator/bridge.cpp)이 [공통 제어기](../firmware/components/input_controller/controller.hpp)의 `nextTestKey`를 사용한다. 여섯 번째 키의 해제 리포트 전송 직후 잠그고, 취소하거나 중단된 시험을 다시 활성화하면 첫 키부터 시작한다. [기본판 회귀 시험](../firmware/tests/base.cpp)은 가상 출력으로 검증했다. 실제 iPhone의 키 해제와 LCD 표시는 대기 중이다.
- **P1 완료** · [가상 밴드 수신과 잠금](band.md#제스처-수신과-입력-잠금)을 [InputSession](../firmware/components/input_controller/band_session.hpp)으로 연결했다. 신뢰 미확인·구독 거절·손상 프레임·큐 초과 시 새 입력이 없고 재연결 후에도 잠긴다. 이전 세션의 지연된 호출은 현재 연결을 끊거나 입력을 만들 수 없다. 실물 BLE 수신부와 무선 출력은 연결하지 않았다.
- **P2 완료** · [한영 교차 시험](../research/cross-language.md)에서 G5E 결과를 한글 요청에 잘못 전달했을 때 초안 변경이 255/720건에서 0건으로 줄었다. 전환 전의 늦은 결과도 0건 반영됐다. 영어 모드를 직접 선택한 조건에서는 한글 합성 신호 468건을 영어로 수락해 초안에 넣었다. 확정 전 가상 출력은 세 조건 모두 0건이다. 모델과 거부 기준은 유지했다.
- **P3 완료** · [UCI 481 공개 전완 제스처 평가](../research/uci-gestures.md)에서 36명을 6개 그룹으로 분리했다. 500 ms·등록 정답률 70% 보정 목표에서 기존 대비 미학습 오수락은 95/752 → 34/752건, 등록 정답은 2,037/3,008 → 2,110/3,008건이었다. 등록 정답률이 하락한 사용자도 13명이다. 기존 전체 집계를 본 자료로 수행한 탐색 연구이며 실물 밴드에 적용하지 않았다.
- **P4 오프라인 검증 완료** · [연속 제스처 재생](../research/uci-continuous.md)에서 500 ms·70% 조건과 최근 12회 중 8회 확인을 사용했다. 등록 360구간 안의 정답 중복은 매 판정 출력 시 3,986건에서 0건으로 줄었다. 210구간은 정확히 한 번만 맞혔고 150구간은 놓쳤다. 미표시 중 명령 31건은 별도다. 한 종류씩 제외한 재생에서는 미학습 360구간 중 12구간에서 명령이 나왔다. 실제 BLE·HID 경로에는 연결하지 않았다.
- **P5 오프라인 검증 완료** · [누락과 지연 분석](../research/uci-latency.md)에서 P4 누락 150건을 초기 휴식 대기 53건, 확인 부족 50건, 정답 후보 없음 28건, 조기 출력 18건, 이전 명령 유지 1건으로 분류했다. 초기 휴식과 표의 강도를 구분한 후보는 누락 140건, 공통 정답 191구간의 지연 변화 중앙값 −100 ms, 중복 0건, 미학습 오수락 10/360건이었다. 미표시 중 명령이 31건에서 43건으로 늘어 실물 적용은 보류했다.
- **P6 오프라인 검증 완료** · [미표시 구간 분석](../research/uci-early.md)에서 P5의 43건 중 다음 동작 일치가 31건, 직전 일치가 12건이었다. 70% 목표에서 전환 900 ms와 휴식 후 강한 표 300 ms 조건을 적용하면 각각 22건과 9건으로 줄었다. 단일 성공은 220개에서 229개로 늘었지만 500 ms 이내 정답은 132개에서 126개로 줄었다. 중복 0건, 등록 오답 1건, 미학습 오수락 10/360건은 그대로다. 실제 의도를 알 수 없는 미표시 구간의 명령을 오입력으로 단정하지 않는다.
- **P7 오프라인 검증 완료** · [동작 쌍별 혼동과 상관관계 검사](../research/uci-confusion.md)에서 70% 목표와 기본 사용자 분할 기준으로 손목 폄 → 요측 편위 오수락 2건을 차단했다. 미학습 오수락은 10/360 → 8/360건이다. P6 단일 성공 229건과 시각, 등록 오답 1건, 중복 0건, 미표시 중 명령 31건은 유지됐다. 사용자 그룹을 다시 나눈 다섯 조건에서도 오수락이 각각 2건 줄었으나 한 조건에서는 정상 동작도 1건 차단했다.
- **P8 오프라인 검증 완료** · [굽힘·척측 편위 구분](../research/uci-wrist.md)에서 70% 목표 기본 분할의 두 동작 간 미학습 오수락은 6 → 2건, 전체 미학습 오수락은 8 → 4건이었다. 등록 오답 1건은 무출력이 됐고 정답 229건과 판정 시각은 유지됐다. 한 종류씩 제외한 나머지 등록 정답은 기본 분할에서 유지됐으나 다섯 재분할에서는 1~3건씩 줄었다. 실제 HID에는 적용하지 않았다.
- **다음 작업 제안** · 한 동작만 등록했을 때 굽힘·척측 편위의 정상 명령까지 차단된 구간과 남은 역방향 오수락을 대조한다. 사용자별 기준의 편차가 큰 경우를 확인한다. 완료 기준은 기본 분할과 재분할에서 P8 대비 미학습 오수락, 전체·부분 등록 정답 손실, 미표시 중 명령, 중복과 사용자별 변화를 함께 보고하는 것이다. 독립적인 재착용 검증과 일상 활동별 오입력은 실물 자료를 기다린다.

**수령 후 순서**는 [기본판과 iPhone 숫자 시험](device-checks.md#sticks3와-iphone만-있을-때) → 밴드 채널 진단 → 인증·구독 구현 및 무출력 수신 확인 → 동시 연결에서 수동 활성화한 제스처 한 개 → 사용자별 재착용 필기·지연·전력 평가다. 등록이나 기존 페어링 변경을 요구하면 중단한다.

### 작업 기준과 재현

- P0는 `9b274c8`, P1은 `2824a16`, P2는 `4cc38a5`, P3는 `7f92f77`, P4는 `23f7f05`, P5는 `b79e640`, P6는 `4f1d4fe`, P7은 `b2800c6`으로 `origin/main`에 푸시했다. P8은 `b2800c6`에서 시작했다. 새 대화에서는 `git log -3 --oneline`과 `git status --short -uall`, `git diff`, `git diff --cached`로 다시 확인한다.

#### P8 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 104개가 통과했다. [회귀 시험](../tests/test_uci_wrist.py)은 보정 사용자 분리, 제외 동작의 개인 기준 미사용, 양방향 차단, 시각 경계, 결측과 구간 중복 집계를 확인한다.
- `.venv/bin/python -m tools.benchmark.uci_continuous ~/Downloads/emg+data+for+gestures.zip --wrist`로 P7과 공통 기준만 사용, 개인 중간점만 사용, 등록 조건별 선택을 비교한다. `--goal 80` 및 70% 목표 `--split-seed 1`부터 `5`까지 기존 P7 결과가 모두 재현됐다. [연구 기록](../research/uci-wrist.md)에 오수락과 정상 정답 손실을 함께 남겼다.
- 별도 합성 자료의 `./scripts/diagnostic.sh`가 통과했다. Mac 분석만 변경했다. 전체 `./scripts/verify.sh`와 [실물 시험](device-checks.md)은 실행하지 않았다.

#### P7 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 98개가 통과했다. [회귀 시험](../tests/test_uci_confusion.py)은 미래 신호 제외, 결측·채널 고정·등록 누락 차단, 보정 사용자 분리, 구간별 오류 대조와 기존 집계 보존을 검증한다.
- `.venv/bin/python -m tools.benchmark.uci_continuous ~/Downloads/emg+data+for+gestures.zip --confusion`으로 99·99.5·99.9백분위수 조건을 비교한다. `--goal 80`을 포함한 두 목표에서 기존 P6 집계가 모두 일치했다. 70% 목표의 `--split-seed 1`부터 `5`까지 [추가 분할 결과](../research/uci-confusion.md)도 기록했다.
- 별도 합성 자료의 `./scripts/diagnostic.sh`가 통과했다. Mac 분석만 변경했다. 기기 펌웨어와 실제 입력 경로는 유지했고 전체 `./scripts/verify.sh`와 [실물 검증](device-checks.md)은 실행하지 않았다.

#### P6 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 91개가 통과했다. [C++ 시험](../firmware/tests/continuous_gesture.cpp)은 AddressSanitizer·UndefinedBehaviorSanitizer에서도 통과했다. [통합 시험](../tests/test_uci_early.py)에서 짧은 동작, 약한 판정, 결측 후 출력 금지, 경계와 복수 명령 집계, 미래 신호와 무관한 판정을 확인했다.
- `.venv/bin/python -m tools.benchmark.uci_continuous ~/Downloads/emg+data+for+gestures.zip --early`로 전환 800·900 ms 및 휴식 후 조건을 비교한다. `--goal 80`을 더한 재생을 포함해 두 목표 모두 기존 P5 집계가 일치했다. [연구 기록](../research/uci-early.md)에 43건 대조와 사용자별 변화, 속도와 누락 차이를 남겼다.
- `./scripts/idf.sh build`가 통과했다. 기본 모드와 필기 모델은 유지했고 실제 BLE·HID에는 연결하지 않았다. 전체 `./scripts/verify.sh`와 [실기기 시험](device-checks.md)은 실행하지 않았다.

#### P5 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 87개가 통과했다. [제어기 시험](../firmware/tests/continuous_gesture.cpp)은 AddressSanitizer·UndefinedBehaviorSanitizer에서도 통과했다. [통합 시험](../tests/test_uci_latency.py)은 입력 결측, 초기 휴식, 단독 변경, 과거 시점의 판정 유지, 누락 분류와 같은 구간끼리의 비교를 확인한다.
- `.venv/bin/python -m tools.benchmark.uci_continuous ~/Downloads/emg+data+for+gestures.zip --latency`로 P4와 P5, 초기 휴식만 바꾼 조건과 투표만 바꾼 조건을 비교한다. `--goal 80`으로도 재생했다. 두 목표 모두 기존 P4 집계 전체가 일치했다. P5는 같은 자료를 보고 정한 탐색 조건이다.
- 기본판 `./scripts/idf.sh build`와 별도 합성 자료의 `./scripts/diagnostic.sh`가 통과했다. 공통 제어기의 기본 동작과 장치 입력 경로는 유지했다. 전체 `./scripts/verify.sh`와 [실물 시험](device-checks.md)은 실행하지 않았다.

#### P4 · 2026-12-27

- `./scripts/test.sh`로 C++ 검사와 Python 82개가 통과했다. [C++ 제어기 시험](../firmware/tests/continuous_gesture.cpp)은 AddressSanitizer·UndefinedBehaviorSanitizer에서도 통과했다. [통합 시험](../tests/test_uci_continuous.py)은 합성 신호로 연속 전환, 미학습 제외, 시각 경계와 누락 후 재개를 확인한다.
- 빌드 후 `.venv/bin/python -m tools.benchmark.uci_continuous ~/Downloads/emg+data+for+gestures.zip`를 실행한다. `--goal 80`을 추가한 비교와 사용자별 분포는 [연구 기록](../research/uci-continuous.md)에 있다. 분류 계산을 공통화한 뒤 P3 JSON 전체가 변경 전과 동일했고 P4의 70%·80% 보정값도 P3와 일치했다.
- `./scripts/idf.sh build`와 별도 합성 자료의 `./scripts/diagnostic.sh`가 통과했다. 장치 입력 경로와 필기 모델은 유지했다. 전체 `./scripts/verify.sh`와 [실물 시험](device-checks.md)은 실행하지 않았다.

#### P3 · 2026-12-27

- `.venv/bin/python -m tools.benchmark.uci_rejection ~/Downloads/emg+data+for+gestures.zip`로 500 ms와 250 ms를 재생했다. `--json`을 추가하면 그룹별 보정 조건, 평가 집계와 사용자별 변화의 요약을 출력한다. [연구 기록](../research/uci-gestures.md)에 환경·라이선스·두 목표의 결과를 남겼다.
- `./scripts/test.sh`에서 C++와 Python 76개가 통과했다. [새 시험](../tests/test_uci_rejection.py)은 숫자 예제로 기존 방식과의 일치, 평가 사용자 분리, 제외 동작의 학습 차단, 동점·도달 불가 목표·손상 입력을 확인한다. `./scripts/diagnostic.sh`는 별도 합성 자료만으로 통과했다. 전체 `./scripts/verify.sh`와 실기기 시험은 실행하지 않았다.

#### P2 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 71개가 통과했다. 빌드 후 `.venv/bin/python tests/test_cross_language.py`로 [교차 회귀 시험](../tests/cross_language.cpp)을 반복한다. 영어 학습 230건과 분리한 46건은 모두 정답이었다. 영문자 26개는 영어 배열 확인까지 대기했고 공통 숫자·기호 20개는 전환 없이 확정 후 전달됐다. 가상 리포트는 확정 전 0건, 확정 후 92건이다.
- 별도 DataX 합성 두 획 중 첫 획 도중 영어 → 한글 → 영어로 전환했다. 첫 획은 분류 전에 폐기됐고 두 번째 획만 `a`로 초안에 추가됐다. 교차 시험은 AddressSanitizer·UndefinedBehaviorSanitizer에서도 통과했다.
- `./scripts/idf.sh build`와 `./scripts/firmware.sh ko`로 기본판·한국어판을 빌드했다. `./scripts/integration.sh --prepared`, `./scripts/simulator.sh`, `node simulator/core-test.cjs`와 `node simulator/browser-test.cjs`가 통과했다. 전체 `./scripts/verify.sh`는 실행하지 않았다. 실물은 [검증표](device-checks.md)에 따라 재착용 후 양방향 교차 수락과 실제 호스트 입력기 전환을 확인한다.

#### P1 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 70개가 통과했다. [밴드 회귀 시험](../firmware/tests/band.cpp)과 [별도 메모리 검사](band.md#제스처-수신과-입력-잠금)에서 8개 대기 후 초과, 정상 제스처 뒤 거절·오류, 재활성화에 걸친 탭 프레임 분할 15곳, EMG 중복, 신뢰 상실 시 초안·미전송 키 폐기를 확인했다.
- `./scripts/idf.sh build`로 기본판을 빌드했다. `./scripts/simulator.sh` 후 `node simulator/core-test.cjs`와 기존 합성 모델을 사용한 `./scripts/integration.sh --prepared`가 통과했다. 재현 환경은 [자동화 안내](automation.md)를 참고한다.
- `node simulator/browser-test.cjs`로 오프라인 Chrome에서 구독 거절과 재연결 후 잠금을 확인했다. [터미널 재현](band.md#기기-없이-시험하기)에서도 가상 Space 한 번만 보냈고 재연결 후 `LOCKED` 상태였다. 전체 `./scripts/verify.sh`는 실행하지 않았다.
- `./scripts/soak.sh`에서 가상 시간 제스처 10시간과 재연결 119회, 합계 3시간 이상 필기 패킷 1,382,960개를 확인했다. 실제 BLE 동시 연결, 수신 큐 적정 용량과 처리 지연은 [실물 검증 대기](device-checks.md#밴드-도착-후)다.

#### P0 · 2026-12-27

- `./scripts/test.sh`에서 C++ 검사와 Python 70개가 통과했다. 기본판은 숫자 1~6의 리포트 12건과 일곱 번째 무출력, B 취소, 모드 변경, 구독 상실, 30초 만료와 시계 순환, 12개 누름·해제 위치별 실패 후 재시작을 검사했다. 별도 검사도 `c++ -std=c++17 -Ifirmware/components -DMYOGLYPH_BASE -fsanitize=address,undefined firmware/tests/base.cpp -o .build/base-sanitized && .build/base-sanitized`로 통과했다.
- `./scripts/idf.sh build`로 기본판 770,736바이트, `./scripts/firmware.sh ko`로 한국어판 1,113,792바이트 빌드를 확인했다. `./scripts/simulator.sh` 후 `node simulator/core-test.cjs`에서 한국어 키 순서와 B 취소, 가상 시간 29,999 ms에 완료 후 30,000 ms에도 6/6 표시와 잠금 유지를 확인했다.
- `node simulator/browser-test.cjs`로 오프라인 Chrome에서 Key test 버튼 여섯 번으로 가상 휴대폰에 ‘한글’이 입력되고 자동 잠기는 것을 확인했다. 이번 P0 검증에는 전체 `./scripts/verify.sh`와 실물 시험을 포함하지 않았다.
- [가상 밴드 명령](band.md#기기-없이-시험하기)을 다시 실행했다. 첫 제스처 한 번만 가상 출력에 기록됐고 구독 거절과 단절 후 재연결 시 마지막 상태는 `LOCKED | band on | hid on | sent 1`이었다. 아래 과거 검증 기록의 테스트 수와 CI 결과는 각 실행 당시 기준이다.

## 구현 범위와 남은 과제

| 단계 | 확인한 내용 | 남은 범위 |
| --- | --- | --- |
| 0 기반 | macOS arm64, ESP-IDF 5.5.4, Python 3.12, C++17 호스트 테스트와 ESP32-S3 빌드 | 다른 Mac에서 새로 복제한 환경 |
| 1 보드 | M5Unified 초기화, 화면 태스크, A/B, 배터리, 자동 소등, 메모리 표시 컴파일 | 실제 핀·배터리·글리프·전력 |
| 2 HID | 키보드·마우스·미디어 GATT, 암호화·구독 확인, 버튼 시험, 두벌식 변환 | 실제 iOS 본딩과 입력 결과, 재접속 |
| [한영 혼합 입력](multilingual.md) | 공통 편집·전환 제어, 영문 키·숫자·한 단어, 가상 휴대폰 자동·수동 확인과 전송 중단 | 실물 입력기 동기화, 일본어 입력 방식 |
| [영문·숫자·기호](../research/english.md) | G5E 46종, 3,126바이트, 합성 평가 92/92와 추가 46/46, 가상 DataX·웹·USB 복구, Python 전체 67개 통과 | 실측 학습과 재착용 평가, 실시간 실물 연결 |
| 한글 입력 | [공통 조합기](hangul.md), 자모·음절 삭제와 초안 확정, 두벌식 순차 전송, 보드용 연습 화면 빌드 | 실물 LCD 글리프, 호스트별 입력기와 실제 전송 간격, 실측 필기 경계 검증 |
| 3 밴드 | [탐색·GATT·CoC 진단](band.md) 빌드, 가상 구독·재연결, DataX와 제스처·EMG·자이로·자세·배터리 응답 시험 | 실물 채널 개설, StickS3 등록·인증, 보안 세션, 실제 구독·데이터 수신과 재연결 |
| 4 제스처 | 설정 편집과 NVS 저장 경로, Mac 제스처→리포트 모의 시험 | 두 실물 연결을 동시에 유지하는 MVP |
| EMG 처리 | [공통 필터와 구간 분석](../research/emg.md), 웹 합성 시험, Mac 연속 로그 분석, 보드 진단 빌드 | 실물 신호와 필터 조건 확인, 재착용 보정 검증, 실측 구간별 자모 분류 |
| 가상 EMG | [착용 실험](../research/wear.md), 6개 변화 요인, 합성 ADC와 학습 특징 저장, Mac·웹 판정 비교 | 실제 센서 배치와 착용별 변화량, 일상 동작의 오입력률 측정 |
| 착용 보정 | [‘한글’ 두 기록으로 위치 추정, 필기 외 동작 차단](../research/alignment.md), 웹·Mac 비교와 진단 빌드 | 실제 채널 배치·보정 실패율, 보드의 개인 보정 절차와 일상 동작 평가 |
| 5 수집 | [Mac 한글 학습실](../tools/trainer/README.md)에서 사용자별 수집·파형 확인, 세션 분리, PyTorch 학습과 INT8 내보내기 | 실물 밴드 연결과 쓰기 안내 시점, 개인별 수집과 재착용 평가 |
| 6 추론 | [CNN·TCN 비교](../research/models.md), 증강, INT8 점수 차이 거부, Mac·웹 재생과 합성 진단 빌드 | 보드 추론 시간, 실측 미등록 입력 거부, 사용자 확인과 실시간 연결 |
| 개인화 | [G5S 필기 습관 학습](../research/habits.md), [Mac 학습 화면](../tools/trainer/README.md#연속-필기-학습), 누적 통계·독립 검증·[G5P 웹 및 보드 진단](profile.md), [세션 적응](../research/live-profile.md), [수정 재학습](../research/feedback.md) | 실측 세션, 기기별 프로필 저장·선택과 지연 |
| 7 연속 필기 | [활동 경계 기반 TCN](../research/continuous.md), 빠른 필기·무휴식·[비정형 필기](../research/irregular.md) 합성 실험과 [AI 경계 검출](../research/boundary.md), [동일 채널 추정](../research/shared.md), 웹 단어 교정, 가상 장시간 검사와 유휴 화면 갱신 제한 | 실측 무휴식 필기 경계, 실제 신호·오입력·전력·장시간 측정 |
| 한글 교정 | [문장 교정](../research/correction.md), 조사·어미 및 음절 경계, 2순위 자모와 개인 단어 연결, 전송 전 확인 | 실측 오교정률, 보드 지연, LCD 가독성 |
| 자동화 | [로컬 전체 검사](automation.md)와 기본판·한국어판·진단 빌드 검사 | 무휴식·비정형 필기 원격 실행 확인 |
| Mac 장치 관리 | [SwiftUI 앱](../tools/manager/README.md), 6개 화면, 가상 진단 이력, 모의 USB·EMG와 설치 차단 검사 | 실물 포트, Bluetooth 수신과 펌웨어 설치 후 부팅 |
| [양방향 USB](usb.md) | 화면 설정과 모델 저장·재조회, 가상 연결 중단·응답 유실·슬롯 복구 시험 | 포트 개방, 잠금과 실제 NVS 보존, 재부팅 및 BLE 동시 부하 |
| 연결 진단 | [USB 상태 수신과 HTML·JSON 보고서](doctor.md), 합성 예제, 모의 USB, 8채널 기록과 G5S·G5P 대조 | USB 열기·리셋 여부, 보드 상태와 실측 지연, 실물 밴드 구독 |
| [개인화 모델 적용](personal-runtime.md) | 가상 DataX 실시간 필기, USB 정답 검사, G5M 합성 복구 후 24/24, G5S 합성 복구 후 6/6 | 실물 구독 연결, NVS 쓰기와 실측 오인식·과잉 복구율 |
| 모델 저장 | [A/B 모델 교체와 복구](model-bank.md), Mac 파일·웹 재생·합성 진단 NVS 빌드, 중단과 손상 각 1,796건 시험 | 실물 전원 차단, NVS 용량, 실측 모델 전송과 기기상 평가 |
| BLE 부하 | [가상 2개 연결](../research/ble-load.md), 무선 사용 시간 경합·CPU 과부하·휴대폰 정지 등 7개 조건을 Mac과 웹에서 시험 | 실물 연결 간격, 재전송과 동시 처리 지연 |
| 장애 복구 | [가상 60일 동안 전송 중단 1,440회](recovery.md), 반복 단절과 신호 중단, 지연 시 잠금, HID 장애 차단 빌드 | 실물 밴드 인증·재연결, 보드 장시간 구동과 iOS 키 해제 |
| 자원 최적화 | [화면 버퍼와 교정기 축소, 유휴 밝기·배터리 조회 조정](resources.md), 가상 유휴 1시간 조회 62회 | 실제 힙, LCD 색상, 소비 전류, 지연 |
| 8 소형화 | 실물 검증 대기 | 기구·배터리·전원 구성 측정 후 이식 |

## 웹 시뮬레이터

[브라우저용 StickS3](../simulator/README.md)는 기존 터미널 도구와 별도로 실행한다. `./scripts/simulator.sh`로 오프라인 HTML을 만든다. 공통 C++ 수신부와 가상 밴드를 WebAssembly로 컴파일한다. ADC는 합성 신호이며 실제 필기 정확도와 기기 지연은 미측정이다.

## 최근 로컬 검증

- 영문·한국어 README에 [목표 연결 구성도](../docs/images/myoglyph-bridge.svg)를 추가했다. 저장소 루트에서 두 README의 미리보기를 열어 밴드 → StickS3 → 호스트 순서를 확인한다. 실물에서는 아이폰과 Bluetooth HID 지원 TV에서 키보드·포인터 동작을 각각 확인해야 한다.

- [UCI 481 공개 실측 연구](../research/uci-gestures.md)에서 36명 두 번째 기록의 500ms 동작 752개 중 타인 기준 548개, 개인 기준 688개가 맞았다. 재현은 `.venv/bin/python tools/benchmark/uci_gestures.py ~/Downloads/emg+data+for+gestures.zip`이다. 실물 Neural Band에서 재착용과 일상 동작 오입력 검증이 남았다.

- 2026-12-27 [한글 합성 특징의 영어 모델 교차 시험](../research/cross-language.md)에서 720건 중 468건을 영어 모델이 수락했다. 공유 패턴 468/600, 별도 패턴 0/120이다. 언어 선택과 HID를 거치지 않은 분류기 시험이다. 재현은 링크의 `./scripts/english.sh`와 Python 명령을 사용한다. `./scripts/test.sh`의 C++ 검사와 Python 67개가 통과했다. 실물에서는 같은 작성자의 재착용 후 한영 교차 수락률과 정상 입력 거부율을 측정해야 한다.

- [문장 교정](../research/correction.md)의 WASM 시험에서 교정 문장 16개와 두 절 조합 72개의 첫 후보, 정상 입력 24개 보존을 확인했다. 합성 필기 26자모에서 ‘오늘낤시가정말좋아요’를 ‘오늘 날씨가 정말 좋아요’로 제안했다. 실측 오교정률과 보드 지연은 미검증이다.
- [오인식 자모 재학습](../research/feedback.md)에서 Chrome이 저장한 수정 한 건을 Mac 학습 모듈로 가져왔다. 누적 121개, 검증 105/120 동점으로 기존 판정을 유지했다. Python 40개, C++ 통합, WASM·Chrome, SwiftUI 합성 시험과 중복·프로필 불일치 차단을 확인했다.
- [실시간 속도 적응과 위치 재보정](../research/live-profile.md)은 합성 20세션의 960자모를 15조건으로 반복했다. 14,400건 중 정답은 기존 4,975개, 위치 보정 12,056개, 속도 적응 포함 12,058개다. 속도 적응으로 인한 오교정 2건이 있어 선택 기능으로 둔다. 실측 파형·기기 지연은 미검증이다.
- [G5P 프로필](profile.md)은 Mac 학습실에서 내보낸 1,660바이트 파일과 명령행 변환 결과가 일치했다. 웹의 빠른 필기 합성 96개에서 정답 수가 77개에서 84개로 늘었다. C++ 통합 검사, Python 39개, WASM과 오프라인 Chrome, Mac 실행, 일반·공용 진단·개인 진단 펌웨어 빌드 및 패키징을 확인했다. 실제 보드 실행은 대기 중이다.

- Mac 연속 필기 학습에서 `./scripts/test.sh`의 C++ 검사와 Python 39개, `./scripts/verify.sh mac`의 앱 실행·누적 학습·사용자 분리 검사를 통과했다. 빠른 필기 합성 2회차에서 검증은 기존과 후보 모두 105/120으로 이전 판정을 유지했다. 별도 평가에서 기본 368/480, 개인 400/480, 오교정 0개, 거부 37개였다. 실측 결과는 아직 없다.

- [동일 채널 추정](../research/shared.md)의 확장 합성 시험에서 같은 채널 72쌍 모두 자모 순서가 맞았고 8쌍은 경계 시각도 맞았다. 평균 절대 오차 53.0 ms, 평균 판정 대기 337.1 ms다. 감쇠 없는 12자모는 1,200개 중 1,165개에서 순서가 일치했다.
- [개인화](../research/habits.md)는 `.venv/bin/python tools/benchmark/habit_report.py`로 세 가지 유형의 두 번째 합성 평가 1,440자모 중 정답 1,182개에서 1,256개로 개선했다. 기존 정답 오교정은 0개, 거부 유지 89개다. 두 번째 검증은 동점이라 누적 통계만 갱신했다.
- [AI 경계 검출](../research/boundary.md)에서 `node simulator/boundary-test.cjs --extended`로 감쇠 없는 576쌍을 비교했다. 채널이 바뀌는 504쌍 중 503쌍을 정확히 구분했고 같은 채널 72쌍은 모두 중단했다. 감쇠 없는 12자모 시험은 1,200개 중 263개가 통과했다. 실제 밴드 채널과 무선 입력은 미검증이다.
- [비정형 필기](../research/irregular.md)는 `node simulator/joined-test.cjs --extended`로 네 조건을 평가했다. 비대칭과 겹침이 있는 1,200세션 중 1,187개에서 모든 자모와 시각이 일치했다. 감쇠가 없는 조건은 모두 중단했다. 실물 파형에서 검출 기준을 검증해야 한다.
- [무휴식 필기](../research/continuous.md)에서 `./scripts/integration.sh --prepared`로 휴식 0패킷의 자모 1,728쌍을 모두 구분했다. `./scripts/simulator.sh` 후 `node simulator/joined-test.cjs`에서 별도 합성 120세션 × 12자모의 순서와 경계 시각이 일치했다. Python 38개, 기존 필기·착용 검사와 일반 펌웨어 빌드도 통과했다. 실제 밴드에서 두 단계 가정과 속도 변화를 검증해야 한다.
- [빠른 필기](../research/continuous.md)에서 `./scripts/integration.sh`로 세 가지 휴식과 두 가지 검출 방식에 대해 합성 자모 쌍 10,368건을 재생했다. 47 ms 휴식에서 빠른 필기로 1,728쌍 모두 구분했고 23 ms에서는 모두 추론 전에 차단했다. 이 비교에는 무휴식 모드를 포함하지 않았다.
- [자동 보정 평가](../research/alignment.md)에서 `.venv/bin/python tools/benchmark/alignment_report.py`로 7조건 × 3속도 × 8개 재현 번호를 검사했다. 조건별 576자모 중 반 칸 이동 정답은 171개에서 576개로 늘고 필기 외 동작 강도 50에서 추가 채택은 476건에서 0건으로 줄었다. 복합 30은 24세션 중 2개가 잠겨 정답이 558개에서 524개로 줄었고 복합 50은 전부 잠겼다. 합성 시험 결과이며 실측 성능은 미확인이다.
- [착용 실험](../research/wear.md)에서 32개 합성 세션의 신호 태그·검출·판정·점수 차이가 Mac과 WASM에서 일치했다. `./scripts/test.sh`, `./scripts/integration.sh --prepared`와 오프라인 Chrome을 검사했다. 합성 ADC 746패킷과 별도 학습 96구간·평가 48구간을 생성하고 TCN을 다시 학습해 합성 모델로 평가했다. 생성기는 호스트 전용이며 일반·진단 펌웨어에 포함하지 않는다.
- [교정 시험](../research/correction.md)에서 내장 단어 169개 보존, 단어 쌍 135개 띄어쓰기, 내장 단어 초성을 바꾼 합성 예시 187개의 첫 후보와 문맥별 순위를 확인했다. 초안 적용 전후의 자동 전송 차단, 잠금과 재활성화 후 예전 후보 거부, 개인 단어 초기화를 검사했다.

- `./scripts/verify.sh`로 일반·진단 빌드와 브라우저·학습실을 순차 검사했다. `.build/sticks3.zip`의 허용 파일 목록과 체크섬을 확인했다. 빠른 필기 커밋 `8d6d3f8`의 GitHub Actions에서 verify와 mac이 모두 통과했다. 비정형 필기는 로컬에서 검사했으며 실물 설치는 수행하지 않았다.
- 두 모델 모두 분할 DataX 프레임에서 ‘한글’ 초안과 확인 후 12개 가상 키 리포트를 확인했다. 연속 TCN의 별도 합성 평가 72구간과 세 속도에 대한 기본 자모 24개를 확인했다. 누락·포화·과거 세션·입력 잠금·큐 초과를 검사했다.
- 가상 제스처 10시간과 재연결 119회, 합계 3시간 이상의 연속 패킷 1,382,960개를 처리했다. 실물 배터리나 실제 무선 연결 시간은 미측정이다.
- `./scripts/calibrate.sh`의 미등록 자모 192개 중 오인식은 점수 기준만 쓰면 91개, 대표 특징까지 비교하면 0개였다. [조건과 해석](../research/models.md#미등록-자모-거부-시험)을 참고한다.

- [모델 비교](../research/models.md)에서 `./scripts/demo.sh --compare`로 두 모델 각각 합성 120구간의 특징과 INT8 예측을 대조했다. Mac 앱에서 한 번의 학습으로 두 모델을 저장하고, 브라우저에서 모델과 세션을 열어 24구간을 재생했다. 잘못된 모델과 합성·실측 불일치, HID 미전송을 확인했다. 실측 정답률과 보드 속도는 미확인이다.

- `./scripts/trainer.sh --smoke`로 SwiftUI 앱에서 수집 중단, 8채널 파형, 가져온 시각 유지, 프로필별 보관과 복원을 확인했다. 합성 72구간으로 학습하고 별도 24구간 모두 Python과 Mac에서 실행한 C++의 특징 및 INT8 판정이 일치한 뒤 `weights.hpp`를 저장했다. `./scripts/demo.sh`의 기존 명령행 경로도 통과했다.

- [EMG 시험](../research/emg.md)에서 기본 4초 합성 동작 3개와 휴식 0개를 확인했다. 누락·포화·채널 고정은 손상된 두 번째 구간을 제외했다. 단일 잡음과 장시간 활성은 채택하지 않았다. C++ 검출기의 AddressSanitizer·UndefinedBehaviorSanitizer 검사, WASM과 오프라인 Chrome 조건별 시험, Mac 연속 센서 형식의 합성 입력 검사가 통과했다.

- 현대 한글 11,172개 음절 모두 C++ 분해·재조합 및 WASM → HID 바이트 → 가상 두벌식 입력기 왕복 검사를 통과했다. AddressSanitizer와 UndefinedBehaviorSanitizer로 C++ 조합·편집·중단 검사를 실행했다. 오프라인 Chrome에서 초안 수정, 확정 전 미전송, 언어 확인, 취소·연결 해제와 좁은 화면을 확인했다. [재현 방법](hangul.md)

- [밴드 시험](band.md)에서 프레임 분할 위치별 재조립, 합쳐진 메시지, 구독 거절, 이전 세션, 순번 누락·중복, 손상된 입력과 시간 초과를 확인했다. C++ 밴드 시험은 AddressSanitizer와 UndefinedBehaviorSanitizer에서도 통과했다. 진단 이미지의 DataX 자체 검사는 Mac에서 실행하고 ESP32-S3용으로 빌드했다.

- `node simulator/core-test.cjs`와 `node simulator/browser-test.cjs`로 WebAssembly 동작과 오프라인 Chrome을 검증했다. 기본 자모 24개, 시연 후 잠금, 언어 변경, 키 누름과 해제, 0.9초 버튼, 재연결, 오류 주입, JSONL 파형, 좁은 화면을 확인했다.

- `./scripts/test.sh` 통과. C++ 상태·키 리포트·시간 경계·프레임 오류 검사, Mac 시뮬레이션, Python 60개 테스트를 실행했다. 선택적 Mac 어댑터도 설치한 환경이다.
- `./scripts/idf.sh build` 통과. 기본판 770,736바이트, 한국어 선택판 1,113,632바이트. 합성 경계 모델로 진단 빌드 통과. 진단 앱 이미지 1,168,720바이트. 앱 파티션에 각각 약 49.8%, 27.5%, 23.9%가 남았다.
- 진단 빌드에서 합성 학습 72구간, 별도 합성 평가 24구간을 사용했다. 평가 24개 모두 Python과 C++의 64개 특징과 INT8 예측이 일치했다. 인공 패턴의 구분은 실제 한글 정확도를 측정하지 않는다. 진단 이미지의 보드 실행 결과도 아직 없다.
- 생성한 오프라인 HTML을 헤드리스 Chrome에서 렌더링해 확인했다. 장치 플래시, Bluetooth 연결, 계정 로그인, 인증 정보 조회는 수행하지 않았다.
