# 영문·숫자·기호 필기 학습

영어 모드에서 소문자 26개, 숫자 10개, 기호 10개를 같은 모델로 판정한다. 번호 0~45의 순서는 아래와 같다.

```text
abcdefghijklmnopqrstuvwxyz0123456789.,?!-_@/:'
```

대문자는 Shift로 한 글자에 적용한다. 대소문자 손동작을 따로 배우지 않는다. 한글 G5S와 G5P는 이 목록에 적용하지 않는다. [한영 혼합 입력](../development/multilingual.md)의 언어 선택을 유지한다.

## 기기 없이 재현하기

`./`에서 실행한다. Python 가상 환경을 준비했다면 먼저 활성화한다.

```sh
./scripts/english.sh
python3 tools/lab.py recognize --english --mock --writer demo \
  --model .build/fixture/model.g5e --labels 'test-2@3!'
```

마지막 JSON 줄의 preview가 `test-2@3!`인지 확인한다. 스크립트는 합성 학습 230구간과 평가 92구간을 따로 만들고 USB 검사에 쓸 추가 46구간을 english.jsonl로 저장한다. 문자마다 지정한 두 채널 자극 순서를 바탕으로 신호를 생성하므로 이 시험으로 사람의 필기 정확도를 추정할 수 없다.

- 웹에서 `./scripts/simulator.sh`로 만든 .build/StickS3.html을 연다. **필기 입력 → 확인 후 전송 → 입력 활성화 → English**에서 기호와 숫자를 누르면 합성 ADC 신호를 만들어 C++ 엔진으로 판정한다. 기본 합성 모델만 내장한다.
- Mac은 `./scripts/manager.sh`에서 가상 USB와 **영문·숫자·기호 G5E · 합성**을 선택한다. .build/fixture/model.g5e를 전송하고 같은 폴더의 english.jsonl로 검사한다. 한 번에 최대 64건이다. 이전 모델만 맞히는 서로 다른 정답 사례가 연속 3건이면 이전 슬롯으로 복구하는 경로를 시험할 수 있다.
- 진단 펌웨어는 부팅 시 합성 시험 결과를 G5E1 로그로 남긴다. 일반 펌웨어에서 실제 밴드 입력과 HID를 잇는 작업은 남아 있다.

## 별칭별 모델 만들기

학습은 Mac 명령행에서 한다. 출력은 기존 파일과 겹치지 않는 경로를 지정한다.

```sh
mkdir -p .local
python3 tools/lab.py strokes --english --mock --writer demo --session A \
  --repeat 5 --seed 1 .local/train-en.jsonl
python3 tools/lab.py strokes --english --mock --writer demo --session B \
  --repeat 2 --seed 84 .local/test-en.jsonl
python3 tools/lab.py train-english --writer demo --train .local/train-en.jsonl \
  --test .local/test-en.jsonl --out .local/demo.g5e
```

실측은 본인 밴드의 인증과 형식 확인을 마친 기록만 사용한다. strokes에서 --mock과 --seed를 빼고 --format-confirmed와 --labels로 실제 순서를 명시한다. meta-neural-py 센서 NDJSON을 표준 입력으로 전달한다. 예를 들어 명령 끝에 `< .local/session.ndjson`을 붙인다. 검출 개수가 같아도 누락과 오검출이 겹칠 수 있으므로 학습 전 정답을 검토한다. 원본과 별칭 해시, 모델은 로컬에만 보관한다.

[학습기](../tools/model_training/english.py)는 최소 두 문자와 문자별 학습 3건 이상, 별도 평가 세션의 해당 문자 예시를 요구한다. 사용자나 출처가 섞이거나 세션·특징이 중복되면 중단한다. 64개 특징 각각의 중앙값과 학습 거리 분포에서 허용 반경을 계산한다. [C++ 판정기](../firmware/components/inference_engine/latin.hpp)는 절댓값 차이의 합이 가장 작은 문자를 찾는다. 반경 밖, 동점, 차순위와의 상대 차이 15% 미만은 기본 설정에서 거부한다. 평가 보고서는 오인식과 거부를 구분하며 미학습 문자의 수락·거부도 별도로 집계한다.

G5E1 파일은 44바이트 헤더와 문자당 67바이트로 최대 3,126바이트다. 헤더는 G5E1, 이후 본문 CRC32, 합성 여부, 문자 수, 최소 차이(%), 예약 0, 별칭 SHA-256 순서다. 각 항목은 문자 번호, 2바이트 반경, 64바이트 중심값이다. 정수는 리틀 엔디언이다. 검사값과 별칭은 손상과 혼동을 찾는 용도로만 사용한다.
