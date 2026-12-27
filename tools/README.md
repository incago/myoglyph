# Mac에서 기록하고 평가하기

[장치 관리 앱](manager/README.md)은 `./scripts/manager.sh --open`으로 실행합니다.

[연결 진단](../development/doctor.md)에서 USB 상태, 채널별 신호와 개인화 모델 호환성을 확인합니다.

학습한 G5M과 G5S를 사용자별로 보관하고 복구하려면 [Mac 모델 저장 명령](../development/model-bank.md)을 참고하세요.

이 문서의 실행 위치는 ./입니다. Python 3.12를 사용합니다. [설치와 합성 예제](../README.md)를 먼저 확인하세요.

화면에서 수집과 학습을 진행하려면 [Mac 한글 학습실](trainer/README.md)을 사용하세요. 아래 명령으로 만든 라벨 포함 JSONL도 학습실의 **세션 가져오기**에서 읽을 수 있습니다.

## 가상 EMG 생성

[착용 조건별 생성과 평가](../research/wear.md)에서 `tools/lab.py stress` 명령을 사용하세요. `--packets`는 합성 ADC를, `--features`는 연속 필기 학습용 합성 특징을 저장합니다. 두 파일은 아래의 실측 수집 형식과 구분합니다.

## 수집

- `mock`은 지정한 자모별로 인공 신호를 생성합니다. `--seed`가 같은 자료를 학습·평가에 반복 사용하지 마세요.
- `import`는 meta-neural-py.sensor.v1 JSONL의 EMGBatch.values를 읽습니다. 자모별 64개 패킷으로 미리 자른 기록이 필요합니다. 라벨 순서에 맞는 구간만 전달하세요. 원본 바이트와 일치하는지 별도로 인증하지 않습니다.
- `record`는 동일한 표준 입력 스트림에서 자모를 먼저 안내하고 256개 패킷을 기다린 뒤 64개 패킷을 기록합니다. 이미 버퍼링된 파일에는 안내 시간이 맞지 않습니다.
- [live.py](emg_recorder/live.py)는 선택적으로 meta-neural-py 0.1.0a1의 기존 macOS 등록 정보를 사용합니다. 별도 페어링이나 등록을 수행하지 않습니다. 기기 증명과 EMG 설정 확인에 성공해야 수집합니다. 실제 밴드에서 검증되지 않았고, 공개 키가 없는 등록은 거부될 수 있습니다. [인증 경계](enrollment/README.md)를 확인하세요.

다음은 실물 수집을 준비한 경우에만 사용하는 예입니다. 명령 실행 후 기기 UUID를 숨김 입력으로 받습니다. 다른 날 밴드를 다시 착용하고 별개 세션 이름과 파일로 반복합니다.

```sh
.venv/bin/python tools/emg_recorder/live.py datasets/day1.jsonl --session day1 --labels ㅎㅏㄴㄱㅡㄹ --repeat 8
.venv/bin/python tools/emg_recorder/live.py datasets/day2.jsonl --session day2 --labels ㅎㅏㄴㄱㅡㄹ --repeat 4
```

기록된 센서 파일을 수동으로 잘라 둔 경우 실제 장치 형식이 2,048 Hz, 8채널, 16비트, 배치 16개, 인코딩 0인지 확인한 뒤 가져옵니다.

```sh
python3 tools/lab.py import datasets/part.jsonl --session part --labels ㄱㅏ --format-confirmed < datasets/trimmed.jsonl
python3 tools/lab.py view datasets/part.jsonl datasets/signals.html
```

한 구간은 500 ms입니다. 현재는 미리 경계를 정합니다. 화면 안내와 실제 손의 동작이 맞는지 파형을 보고 확인하세요. 입력이 끊기면 이전에 완료한 예시만 남습니다. 기존 파일은 덮어쓰지 않습니다.

[연속 필기 실험](../research/continuous.md)에서 `strokes`로 구간 특징을 추출하고 `train --strokes`로 별도 TCN을 학습한 뒤 `recognize`로 재생할 수 있습니다. [미등록 자모 보정](../research/models.md#미등록-자모-거부-시험)은 `train --calibrate`를 사용합니다.

## 연속 신호에서 활동 구간 찾기

`./scripts/test.sh`로 분석 도구를 빌드한 뒤 `python3 tools/lab.py segment --mock`을 실행하세요. [EMG 분석 안내](../research/emg.md)에서 실제 연속 로그 입력 형식과 구간별 출력 필드를 확인할 수 있습니다. 활동 후보에 자모 라벨을 자동으로 붙이지 않습니다.

## 학습과 이식 전 확인

```sh
.venv/bin/python tools/lab.py train --train datasets/day1.jsonl --test datasets/day2.jsonl --out models/personal-v1
c++ -O2 -std=c++17 -Ifirmware/components -Imodels/personal-v1 tools/benchmark/replay.cpp -o .build/personal-check
.build/personal-check models/personal-v1/model.g5m < models/personal-v1/vectors.txt
```

학습에 여러 파일을 넣을 수 있습니다. 두 그룹의 세션명이 달라야 하고 동일 파형의 재사용을 차단합니다. 자모 종류는 양쪽에 동일하게 두 개 이상 있어야 합니다. `evaluation.json`에 평가 구간 수와 FP32·INT8 결과를 남깁니다. 기본 CNN은 1위 동점을 거부합니다. `train`에 `--arch tcn --augment --min-gap 10`을 추가하면 경량 TCN과 학습 데이터 증강을 사용하고 상위 두 점수의 상대 차이가 10% 미만인 구간도 거부합니다. [평가 지표](../research/models.md)에서 미등록 자모와 휴식 구간에 대한 한계를 확인하세요. 반복적인 튜닝과 최종 성능 판정에는 추가 세션을 확보하세요.

INT8 내보내기는 전용 [C++ 추론기](../firmware/components/inference_engine/cnn.hpp)용입니다. 실제 개인 모델은 펌웨어에 자동으로 넣지 않습니다. `vectors.txt`에는 평가용 원시 신호가 포함됩니다. `.build/`, `datasets/`, `models/` 밖으로 복사할 때 개인정보를 확인하세요.
