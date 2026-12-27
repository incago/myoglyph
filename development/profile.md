# Mac 개인화 프로필을 웹과 StickS3에서 비교하기

Mac에서 [연속 필기 학습](../tools/trainer/README.md#연속-필기-학습)을 완료하면 활성 판정이 있는 회차에 `profile.g5p`가 생긴다. 웹과 ESP32 진단에서는 동일한 합성 G5S 모델에 맞는 합성 프로필만 허용한다. 실측 자료를 합성으로 바꾸어 사용하지 않는다.

## 기기 없이 실행하기

[도구 준비](automation.md) 후 저장소 루트에서 실행한다. 기존 개인화 자료가 있으면 원래 학습에 사용한 모델을 보존한다. 모델을 새로 학습하면 프로필과 호환되지 않을 수 있다.

```sh
./scripts/demo.sh --fixture
./scripts/stroke-model.sh
./scripts/simulator.sh
./scripts/trainer.sh --open
```

1. Mac 학습실에서 **연속 필기 학습 → 빠른 필기 → 새로 학습 → 저장 폴더 열기**를 선택한다. 학습 기록은 G5H에, 실제 판정에 사용하는 평균값은 G5P에 저장된다. 이전 판정 유지 시 누적 통계가 늘어도 G5P 내용은 같을 수 있다. 기본 판정 유지 시 G5P는 없다.
2. `.build/StickS3.html`을 열어 **근전도 신호 → 연속 필기 → 개인화 프로필**을 펼친다. **빠른 필기 예제 적용**으로 바로 시험하거나 별칭 `demo-fast`와 G5P를 선택해 **파일 적용**을 누른다. 느린 필기는 `demo-slow`, 외부 세션은 수집 때 정한 별칭을 쓴다.
3. 상단은 고정된 빠른 필기 합성 96개에 대한 기본·개인 판정 비교다. 모든 사용자에 같은 예제를 사용하므로 실제 개인 성능 평가는 학습실의 별도 평가 세션을 확인한다. 아래 문구는 가상 밴드를 통해 다시 인식한다. 개인화로 바뀐 자모에는 원래 후보와 새 후보가 표시된다. 동일 채널 추정에는 활성 프로필의 평균 동작 길이도 반영된다.
4. **해제**, 창 닫기, 초기화 또는 파일 교체 실패 시 이전 판정을 해제한다. 파일을 서버나 브라우저 저장소에 저장하지 않는다. 전송할 초안은 별도로 확인한다.

기존 G5H는 아래 예시처럼 변환한다. 출력 파일이 이미 있으면 중단한다.

```sh
.venv/bin/python tools/profile_pack.py --profile /path/to/profile.g5h --writer demo-fast --output /path/to/profile.g5p
```

## ESP32 진단 이미지

```sh
./scripts/profile-board.sh .build/fixture/demo-fast.g5p demo-fast
# 선택한 합성 프로필로 바꿀 때
./scripts/profile-board.sh /path/to/profile.g5p demo-fast
```

G5H도 같은 방법으로 지정할 수 있다. 빌드는 `.build/profile-input/`에 선택한 판정값을 준비하고 `.build/profile-board/`에 전용 이미지를 만든다. 이전 전용 빌드가 교체된다. 빌드 실패 시 남아 있는 이미지를 사용하지 않는다. 두 폴더는 개인 자료로 관리한다. 일반 펌웨어에는 프로필이 없고 공용 진단 이미지와 웹 페이지에는 고정 합성 예제만 포함한다. 배포 묶음은 개인 빌드 폴더를 읽지 않는다.

부팅 진단 코드는 무선 초기화 전에 G5P를 읽어 96개 합성 표본의 정답·오교정·거부 수를 직렬 로그에 남기고, 개인 판정을 적용해 ‘한글’ 합성 입력을 확인한다. 진단 신호는 HID로 보내지 않는다. 보드 내 프로필 변경에는 재빌드가 필요하다. 현재 기기에서 파일을 직접 받아 저장하거나 실제 밴드 입력에 적용하지 않는다.

## 형식과 검증

G5P1은 1,660바이트다. 정수는 리틀 엔디언이다. 8바이트 형식·출처, 모델과 별칭의 SHA-256 각 32바이트, 기본 자모 순서대로 평균 시간 2바이트와 특징 64바이트씩 24개, 마지막 CRC32 4바이트다. 등록하지 않은 행은 0이다. 세션 목록과 원본 신호는 제외한다. CRC와 별칭 대조로 변조 방지나 사용자 인증을 보장하지 않는다. 신뢰하는 로컬 파일만 사용한다.

```sh
./scripts/test.sh
./scripts/integration.sh --prepared
node simulator/core-test.cjs
node simulator/browser-test.cjs
./scripts/verify.sh mac
./scripts/idf.sh build
./scripts/idf.sh -B ../.build/diagnostic -DGLASS5IDE_MOCK_CNN=ON build
python3 tools/ci/package.py
```

로컬 빠른 필기 예제에서 96개 중 기본 정답 77개, 개인 정답 84개, 교정 성공 7개, 오교정 0개, 거부 6개였다. 실물의 부팅·처리 시간·메모리·전송 여부는 [검증표](device-checks.md)에 따라 확인해야 한다.
