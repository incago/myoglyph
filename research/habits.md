# 개인별 연속 필기 학습

[Mac 한글 학습실의 연속 필기 학습](../tools/trainer/README.md#연속-필기-학습) 또는 명령행 도구에서 정답을 확인한 자모를 사용자별로 누적합니다. [연속 필기](continuous.md) 구간을 쓰는 G5S 모델에 적용합니다. [SwiftUI 한글 학습실](../tools/trainer/README.md)의 고정 길이 G5M 모델과는 별도로 관리합니다. 인식한 문장을 자동으로 학습하지 않습니다.

[G5P 배포 절차](../development/profile.md)에서 학습실의 활성 판정을 웹 시뮬레이터와 ESP32 진단 이미지에 적용할 수 있습니다.

[수정 피드백](feedback.md)은 이전 판정을 재현한 후 확인한 자모만 추가합니다.

## 합성 실험 열기

`./`에서 [환경 준비](../development/automation.md)를 마친 뒤 실행합니다.

```sh
./scripts/stroke-model.sh
.venv/bin/python tools/benchmark/habit_report.py
open .build/habits.html
```

오프라인 보고서에서 가상 사용자, 학습 차수와 자모를 바꿔 보세요. 표본 수, 평균 동작 시간, 시간에 따른 8채널 상대 세기와 기본 모델 대비 정답 수를 확인할 수 있습니다. 이 보고서는 합성 예시만 포함합니다. 수치 결과는 `.build/habits-report.json`에 저장됩니다.

## 프로필 만들기와 적용

아래 예시는 **합성** 전용입니다. 기본 24자모를 각 다섯 번씩 사용하고 세션별로 다른 신호를 만듭니다. `--confirmed`는 자모 순서와 정답을 확인했다는 의미입니다.

```sh
mkdir -p .local/habits
folder=$(mktemp -d .local/habits/demo.XXXXXX)
model=.build/fixture/model.g5s
keys=ㄱㄴㄷㄹㅁㅂㅅㅇㅈㅊㅋㅌㅍㅎㅏㅑㅓㅕㅗㅛㅜㅠㅡㅣ
for i in 86100 86101 86102 86103 86104 86105; do
  .venv/bin/python tools/lab.py strokes "$folder/$i.jsonl" --session "trial-$i" \
    --mock --writer demo-fast --style fast --seed "$i" --labels "$keys$keys$keys$keys$keys"
done
.venv/bin/python tools/lab.py habits "$folder/first.g5h" --confirmed --writer demo-fast \
  --model "$model" --train "$folder/86100.jsonl" --validate "$folder/86101.jsonl" --test "$folder/86102.jsonl"
.venv/bin/python tools/lab.py habits "$folder/next.g5h" --confirmed --writer demo-fast \
  --model "$model" --previous "$folder/first.g5h" --train "$folder/86103.jsonl" \
  --validate "$folder/86104.jsonl" --test "$folder/86105.jsonl"
.venv/bin/python tools/lab.py recognize --mock --style fast --seed 86106 --labels "$keys$keys" --model "$model" \
  --writer demo-fast --habits "$folder/next.g5h"
```

- `--writer`는 영문, 숫자, 밑줄, 붙임표로 만든 1~40자 로컬 별칭입니다. 사용자가 맞는지 직접 확인하세요. 별칭의 해시는 사용자 인증이나 익명화를 보장하지 않습니다.
- 한 파일은 서로 겹치지 않는 구간을 시간순으로 담은 한 세션입니다. 두 자모 이상, 자모마다 누적 세 표본 이상이 필요합니다. 검증과 평가에 모든 학습 자모를 포함하세요. 새로운 자모를 추가할 때도 이전 자모를 함께 검증합니다.
- `--previous`로 이어서 학습해도 기존 파일은 바뀌지 않습니다. 중복 세션이나 같은 특징의 재사용, 출처·별칭·모델 불일치는 거부합니다. 검증에서 기본 모델의 정답을 하나라도 틀리게 바꾸거나 이전 프로필보다 정답 수가 줄면 새 파일을 만들지 않습니다. 동점이면 이전 판정을 유지하고 새 통계만 누적합니다. 평가 결과는 선택 후에 측정합니다.
- `selected`는 새 판정 적용(`candidate`), 이전 판정 유지(`previous`), 기본 모델 유지(`base`)를 나타냅니다. `validation`은 새 후보, `test`는 실제 선택된 판정의 결과입니다.
- 인식 결과의 `base_prediction`과 `base_gap`은 원래 자모와 점수 차이입니다. `adapted`가 참이면 개인화로 순서가 바뀌었으며 새 점수 차이는 계산하지 않아 `gap`을 0으로 둡니다. 원래 판정으로 돌아가려면 `--habits`를 생략하세요.

실측에는 본인 자료만 사용합니다. [기록 형식](continuous.md)에 따라 새 세션을 `strokes --format-confirmed --writer 별칭`으로 저장하고 실측 G5S 모델과 함께 사용합니다. 합성용 `--mock`과 `--style`은 제외합니다. 정답이나 별칭이 없는 예전 기록에 자동으로 사용자 정보를 붙이지 않습니다. [착용 보정](alignment.md)을 함께 쓰면 보정 기록도 동일 별칭의 별도 세션이어야 합니다. 같은 기준 착용 상태에서 학습하고 보정 후 결과는 다시 확인하세요. 기본 모델 자체의 학습 데이터와 새 평가 기록이 겹치지 않는지도 확인해야 합니다. G5S 파일만으로는 기존 학습 세션 목록을 확인할 수 없습니다.

프로필에는 자모별 특징 합계, 시간, 표본 수, 판정에 쓰는 통계, 중복 검사용 해시가 있습니다. `.g5h`도 개인 데이터입니다. `.local/`에 보관하고 신뢰하는 파일만 사용하세요. 임의 변경이나 다른 사람의 별칭 사용을 기술적으로 막지는 않습니다. Git에는 넣지 않습니다.

## 판정 방식

[학습기](../tools/emg_recorder/habits.py)는 자모의 평균 시간과 8개 시간대 × 8개 채널의 평균 특징을 계산합니다. 각 구간에서 가장 강한 값을 127로 맞추므로 절대 근전도 크기는 학습하지 않습니다. [C++ 판정기](../firmware/components/inference_engine/habits.hpp)는 시간 차이와 특징별 절대 차이를 합산합니다. 프로필의 추론용 표는 24자모 기준 1,584바이트입니다.

기존 모델이 채택하고 상위 두 점수 차이가 50% 미만일 때만 두 후보를 비교합니다. 두 자모의 표본이 모두 필요합니다. 2순위 후보의 평균 시간에서 두 배를 넘거나 절반에 못 미치거나 특징 거리가 먼 경우에는 바꾸지 않습니다. 미등록 거부 기준이 있는 모델은 2순위도 해당 기준을 통과해야 합니다. 개인화는 자모 경계의 누락이나 기존 거부를 복구하지 않습니다. 공통 필기 처리기는 세션에 명시한 프로필만 사용하고 중단하면 참조를 해제합니다. 보드의 개인 파일 저장·불러오기와 무선 입력은 실물 검증 전입니다.

## 합성 평가

기본 모델의 학습과 분리한 신호에서 빠른 유형은 29~41패킷, 느린 유형은 69~88패킷을 사용했습니다. 두 유형은 이웃 채널의 혼합 방향과 전후반 상대 세기도 다릅니다. 속도만의 효과는 이 시험으로 알 수 없습니다. 두 차수에 각각 학습 120개, 검증 120개, 평가 480개를 사용했습니다. 차수 간 평가 기록은 다릅니다.

| 2차 평가 | 기본 정답 | 개인화 정답 | 바로잡음 | 오교정 | 거부 유지 |
| --- | ---: | ---: | ---: | ---: | ---: |
| 기본 | 480 | 480 | 0 | 0 | 0 |
| 빠른 유형 | 368 | 400 | 32 | 0 | 37 |
| 느린 유형 | 334 | 376 | 42 | 0 | 52 |

빠른 유형과 느린 유형은 첫 학습에서 개인화를 적용했고, 두 번째 검증은 동점이라 기존 판정을 유지했습니다. 기본 유형은 두 번 모두 기본 판정을 유지했습니다. [실물 검증표](../development/device-checks.md)에 따라 착용자별 재검증이 필요합니다.
