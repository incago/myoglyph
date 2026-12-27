# StickS3 자동 빌드와 통합 검사

`./`에서 실행합니다. GitHub Actions 진입점은 [esp32.yml](../.github/workflows/esp32.yml), 로컬 진입점은 [verify.sh](../scripts/verify.sh)입니다. 두 경로에서 같은 검사 스크립트를 사용합니다. 등록, 페어링, 포트 열기, 플래시 쓰기, 모니터 연결은 실행하지 않습니다.

## 실행

Python 3.12, C++17, Node.js 22 이상과 Chrome이 필요합니다. Mac의 SwiftUI 시험에는 Xcode 개발 도구와 로그인된 데스크톱이 필요합니다. 새 환경에서만 다음 명령으로 의존성을 설치하세요. 밴드 연동용 선택 패키지가 없으면 어댑터 시험은 건너뜁니다.

```sh
python3.12 -m venv .venv
.venv/bin/python -m pip install -r tools/requirements.txt
npm install --prefix .tools/browser-tests --ignore-scripts --no-audit --no-fund playwright-core@1.56.1
./scripts/setup-wasm.sh
./scripts/setup-idf.sh
```

이후 `./scripts/verify.sh`로 전체 실행합니다. Linux에서는 `CHROME_PATH=/usr/bin/google-chrome ./scripts/verify.sh`처럼 브라우저 경로를 지정합니다. 이 Mac에서는 기존 도구가 준비돼 있습니다. 각 단계가 같은 출력 경로를 사용하므로 한 작업 폴더에서는 순차 실행하세요.

| 선택 실행 | 검사 범위 |
| --- | --- |
| `./scripts/test.sh` | C++ 제어기·통신·EMG·한글, Python 도구, 모델 판정과 패키징 검사 |
| `./scripts/verify.sh host` | 기본 검사, 모델 재생, 연속 필기, 미등록 자모 보정, 가상 장시간 시험, WASM 및 오프라인 Chrome |
| `./scripts/verify.sh mac` | SwiftUI 빌드·서명 확인, 학습실 합성 프로필과 [장치 관리 앱](../tools/manager/README.md)의 가상 진단·화면 검사 |
| `./scripts/verify.sh firmware` | ESP32-S3 기본·한국어 선택·진단 이미지 빌드, 대상 칩·파티션·이미지 종류와 크기 검사 |
| `./scripts/integration.sh` | 시험 모델 생성 후 AddressSanitizer와 UndefinedBehaviorSanitizer로 두 입력 경로 검사 |
| `./scripts/soak.sh` | 시간 가속 제스처 및 연속 신호 반복 시험 |
| `./scripts/calibrate.sh` | 학습·보정·최종 평가를 분리한 미등록 자모 시험 |

## 어떤 실패를 찾는가

- [모델 저장 시험](model-bank.md)은 통합 검사에서 중단·손상과 Mac 파일 재시작을, 웹 검사에서 이전 모델 복구와 재생을 확인합니다.
- [BLE 부하 시험](../research/ble-load.md)은 기본 검사에서 C++로, 웹 검사에서 WASM으로 실행합니다. 패킷 보존, 큐 상한과 별도 가상 출력의 잠금을 확인합니다.
- [장애 시험](recovery.md)은 가상 60일의 전송 중단과 타이머 순환, EMG 중단, 복구 후 잠금을 검사합니다.
- 고정 구간 검사는 별도 합성 평가 기록 24개를 읽어 2조각으로 분할한 DataX 프레임으로 전달합니다. 활동 구간 검출과 특징 계산, CNN·TCN 분류, 초안 ‘한글’, G K S R M F의 USB 키 코드와 누름·해제 12개를 비교합니다. 잠금, 중복 결과, 패킷 누락, 시계 래핑, 전송 중 단절과 해제 리포트 실패를 주입합니다.
- [개인화 시험](../research/habits.md)은 `.venv/bin/python tools/benchmark/habit_report.py`로 세 가지 가상 필기 유형에 두 차례씩 학습·검증·평가를 실행합니다. `node tests/habits-browser.cjs`로 오프라인 보고서와 좁은 화면을 검사합니다.
- [문장 교정](../research/correction.md)은 `node simulator/sentence-test.cjs`로 문장과 두 절 조합, 정상 문장 보존을 확인합니다. Chrome에서 26자모 재생과 30초 제한을 검사합니다.
- [수정 자모](../research/feedback.md)는 Chrome에서 한 구간만 선택해 저장하고 `.venv/bin/python tests/feedback.py`에서 같은 판정의 재현과 재학습을 검사합니다. Mac 시험은 별도 합성 파일을 생성합니다.
- [동일 채널 추정](../research/shared.md)도 경계 시험에 포함합니다. 자모 순서와 경계 시각 일치를 분리하고 중단 수, 추정 오차와 판정 대기를 기록합니다.
- [AI 경계 검출](../research/boundary.md)은 연속 필기 모델 학습 시 별도 합성 세션으로 결정 트리를 만들고 임계값을 정합니다. 호스트 검증에서 `node simulator/boundary-test.cjs`로 모든 자모 쌍과 12자모 문구를 비교합니다. `--extended`를 추가하면 별도 1,200세션으로 확장합니다. 결과는 `.build/boundary-report.json`과 `.build/boundary-extended.json`입니다.
- [비정형 필기](../research/irregular.md)는 같은 WASM 검사에서 네 조건을 추가로 비교합니다. 감쇠가 있는 세 조건은 각각 90% 이상 성공하고 기존 무휴식 검출기보다 성공 수가 많아야 합니다. 완료한 세션에서 자모 오류가 없어야 하며 감쇠가 없는 시험은 모두 중단해야 합니다. 추가 평가는 `node simulator/joined-test.cjs --extended`로 실행합니다.
- [무휴식 필기](../research/continuous.md)는 C++에서 세 가지 길이로 전체 자모 순서쌍을 검사합니다. WASM 빌드 후 `node simulator/joined-test.cjs`로 자모 12개의 길이와 순서를 바꾼 120개 합성 세션을 평가합니다. 정답, 잘못된 결과, 중단을 세션 단위로 구분합니다. 키 전송이 발생하거나, 완료한 세션에 오인식·잘못된 시각이 있거나, 전체 성공률이 95% 미만이면 실패합니다.
- [가상 EMG 착용 실험](../research/wear.md)은 8개 조건과 4개 재현 번호로 생성한 32개 세션을 C++ 실행 파일과 WASM에서 각각 처리합니다. [착용 위치 보정](../research/alignment.md) 상태와 이동량, 차단 결과, ADC 비교 태그와 판정 수, 자모별 결과와 점수 차이가 하나라도 다르면 검사가 실패합니다. 보고서 `.build/wear-report.json`은 로컬에만 남깁니다.
- [연속 필기 검사](../research/continuous.md)는 0.5초 구간을 미리 제공하지 않습니다. 변동 길이의 합성 신호에서 구간을 검출하고 초안까지 연결합니다. 가상 밴드와 키 출력 수집기는 호스트 시험 전용입니다.
- 제스처 시험은 가상 시간 10시간에 클릭 36,000회, 재연결 119회, 중복과 오래된 이벤트를 포함합니다. 연속 신호 시험은 24자모마다 다시 초기화·보정하며 가상 패킷 시간 합계 3시간 이상을 처리합니다. 1,382,960패킷과 14,064자모를 확인합니다. 실제 3시간 무중단 연결, 배터리 시간이나 발열을 측정하는 시험은 별도입니다.
- 화면 변경 검사는 유휴 상태 1시간에 최초 표시·감광·소등을 한 번씩 요청하고, 깨우기·PIN·모드·초안 변경은 표시하는지 확인합니다. 디버그 화면 외에도 USB 호스트 연결 중에는 2초마다 [진단용 상태](doctor.md)를 출력합니다. 자동 시험은 포트를 열지 않고 합성 메시지와 가상 포트를 사용합니다.

## 결과와 GitHub Actions

전체 실행 성공 시 `.build/sticks3.zip`에 `standard/`, `diagnostic/`, `StickS3.html`, `manifest.json`을 넣습니다. 두 이미지 폴더에는 부트로더·파티션 표·앱 이미지와 주소 정보가 있습니다. 진단 빌드에는 합성 가중치만 포함합니다. Git 커밋과 미커밋 변경 유무, 각 파일의 SHA-256을 기록합니다. `dirty: true`이면 커밋만으로 빌드 입력을 복원할 수 없습니다. 사용자 세션, 개인 모델, 시험 로그와 화면 캡처는 묶지 않습니다. 기존 ZIP은 새 실행이 성공한 뒤에만 교체합니다.

앱 파티션은 1,536,000바이트입니다. 빌드 여유가 10% 미만이면 패키징을 중단합니다. 이 값은 프로젝트 회귀 검사 기준입니다. 파티션 구성을 바꿀 때는 [검사기](../tools/ci/package.py)와 테스트도 갱신하세요.

GitHub Actions는 push, pull request, 수동 실행에서 소스와 빌드를 검사합니다. 바이너리와 사용자 모델을 업로드하지 않습니다.

워크플로 정적 검사에는 [actionlint 1.7.9](https://github.com/rhysd/actionlint/releases/tag/v1.7.9) (MIT)를 사용했습니다. 이 Mac에서는 `.tools/actionlint/actionlint .github/workflows/esp32.yml`로 재현할 수 있습니다. 정적 검사와 로컬 실행만으로 GitHub 호스팅 러너의 실행을 확인할 수는 없습니다.
