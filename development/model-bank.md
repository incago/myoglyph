# 개인화 모델 저장과 자동 복구

[공통 C++ 저장 코드](../firmware/components/inference_engine/model_bank.hpp)가 두 저장 공간 A와 B를 검사합니다. 현재 정상본을 남겨 두고 다른 쪽에 새 모델을 씁니다. 저장 후 다시 읽어 내용과 세대 번호를 대조합니다. 같은 모델을 다시 설치하면 불필요한 쓰기를 건너뜁니다.

| 환경 | 지원 범위 | 유지 기간 |
| --- | --- | --- |
| Mac 명령줄 | 사용자 별칭과 출처별 고정 구간 G5M, 연속 필기 G5S | 로컬 파일로 유지 |
| 웹 시뮬레이터 | G5M 두 개와 JSONL 재생, 중단·손상 주입 | 탭 메모리. 모델 해제·초기화·새로고침 시 삭제 |
| StickS3 [USB 관리](usb.md) | 일반·진단 공통, G5M·G5S와 합성·실측 분리 | 별도 NVS 영역, 조회 시 복구 |
| StickS3 합성 진단 이미지 | 내장 합성 CNN·TCN G5M, 부팅 검사와 버튼 저장 | NVS에 유지. 일반 이미지에서는 접근하지 않음 |

[개인화 프로필 G5P](profile.md)는 특정 G5S와 사용자에 연결된 별도 파일입니다. G5S를 바꾸더라도 프로필을 자동 이전하지 않습니다. 이전 G5S로 돌아갈 때는 그 모델에 대응하는 프로필을 사용하세요.

## Mac에서 저장하고 꺼내기

저장소 루트에서 실행합니다. 합성 예제를 준비하지 않았다면 먼저 `./scripts/demo.sh --fixture`와 `./scripts/stroke-model.sh`를 실행하세요.

```sh
./scripts/model-bank.sh demo g5m mock install .build/fixture/model.g5m
./scripts/model-bank.sh demo g5m mock install .build/fixture/tcn.g5m
./scripts/model-bank.sh demo g5m mock status
./scripts/model-bank.sh demo g5m mock export .build/restored.g5m
./scripts/model-bank.sh demo g5s mock install .build/fixture/model.g5s
```

새 저장소라면 첫 설치는 A 1세대, 두 번째는 B 2세대입니다. 매 실행마다 두 파일을 다시 검사합니다. `active`는 선택된 공간, `generation`은 세대, `damaged`는 손상 상태입니다. 0은 정상 또는 비어 있음, 1은 A 손상, 2는 B 손상, 3은 양쪽 손상입니다. `export`는 정상본을 원래 형식으로 내보내며 기존 파일을 덮어쓰지 않습니다. 정상본이 없으면 종료 코드 5를 반환합니다. 읽기 오류가 있는 상태에서는 쓰기와 내보내기를 중단합니다.

별칭에는 영문·숫자·밑줄·하이픈을 1~48자 사용합니다. 실제 수집 모델은 `real`로 구분합니다. G5M과 G5S에는 사용자 식별자가 없으므로 같은 별칭에 다른 사용자의 파일을 넣지 마세요. 저장 위치는 Git에서 제외한 `.local/model-bank/<별칭>.<형식>.<출처>/`입니다. 로컬 권한을 제한하고 임시 파일을 디스크에 동기화한 뒤 이름을 바꿉니다. 파일은 암호화하지 않습니다. 원본 모델은 별도로 보관하세요.

## 웹에서 실패를 재현하기

1. `./scripts/simulator.sh` 후 [웹 시뮬레이터](../simulator/README.md)를 엽니다. **근전도 신호 → 모델 열기**로 `.build/fixture/tcn.g5m`을 선택하고 **세션 열기**로 `.build/fixture/test.jsonl`을 선택합니다.
2. **교체·복구 → 다음 저장 중 전원 차단 모의 시험**을 켜고 **다른 모델로 교체**에서 `.build/fixture/model.g5m`을 선택합니다. 쓰기가 중간에 멈춰도 TCN A1을 유지합니다.
3. 다시 같은 CNN 파일을 선택하면 B2를 사용합니다. **가상 재시작 후 검사**로 B2가 선택되는지 확인합니다.
4. **현재 복사본 손상 후 이전 모델 복구 시험**을 누르면 메모리의 B만 손상시키고 A1로 돌아갑니다. 창을 닫고 재생 결과를 확인합니다. 자동으로 키를 전송하지 않습니다. 교체와 재시작은 입력을 잠그고 미전송 초안을 취소합니다.

## 저장 형식과 한계

[인식 오류로 격리한 G5Q1](personal-runtime.md)은 선택에서 제외합니다. 정상 레코드는 G5B1 식별자 4바이트, 32비트 세대, 원본 모델, 앞부분 전체의 CRC32를 차례로 저장합니다. 정수는 리틀엔디언입니다. [모델 형식](../research/models.md), 길이, 출처, 자모 ID 순서, 가중치와 보정값 범위를 검사합니다. 최신본이 손상되면 검사를 통과한 다른 쪽을 선택합니다. 양쪽이 실패하면 모델 사용을 차단합니다. 복구 시 손상된 파일을 덮어쓰지 않습니다.

체크섬은 저장 이후 손상을 탐지합니다. 원본 파일의 출처나 인식 품질을 보증하지 않습니다. 형식에 맞는 모델의 정확도가 하락했는지는 별도 평가가 필요합니다. 진단 이미지는 추가로 내장 합성 예제의 예상 자모까지 확인합니다.

## StickS3와 검증

`./scripts/verify.sh firmware`로 두 이미지를 빌드합니다. 합성 진단 이미지에서만 Training 화면의 A를 길게 누르면 내장 CNN과 TCN을 번갈아 저장합니다. 부팅 시에는 읽기만 합니다. 저장 위치는 기본 NVS의 `g5_mock_m` 네임스페이스입니다. 가용 공간이 부족하면 저장을 거부하며 페어링 정보나 설정을 지우지 않습니다. USB로 받은 모델은 이 진단 시험에 사용하지 않습니다.

`./scripts/integration.sh --prepared`는 준비한 합성 모델로 [바이트 손상과 중단 검사](../tests/model_bank.cpp), [프로세스 재시작과 내보내기](../tests/model_files.py)를 수행합니다. `node simulator/core-test.cjs`와 `node simulator/browser-test.cjs`는 웹의 선택과 재생을 확인합니다. 모의 중단과 실물 전원 차단은 구분해서 [실물 검증표](device-checks.md)에 기록합니다.
