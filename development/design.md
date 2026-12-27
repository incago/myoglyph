# 동작 구조와 근거

## 주요 설계 결정

다음 작업 제안은 [진행 상황](status.md)에 둔다.

### 2026-12-27 · 초기 휴식과 명령 확신도 분리

**연구 후보**로 [P5 비교 모드](../research/uci-latency.md)를 추가했다. P4에서 초기 휴식 확인 대기로 53개 구간을 놓쳤다. 시작 직후에만 휴식 기준을 완화하고 이미 출력한 명령을 다시 허용할 때는 기존 기준을 유지한다. 동작 확인에는 약한 표도 쓰되 12회 중 8표에 강한 표가 최소 3개 포함되고 현재 판정이 기존 기준을 통과해야 한다.

**채택한 평가 원칙**은 같은 기록에서 두 방식이 모두 맞힌 구간을 짝지어 지연 차이를 구하고, 새로 맞힌 구간과 새로 놓친 구간을 별도로 세는 것이다. P5는 공통 구간의 지연 변화 중앙값이 −100 ms였지만 미표시 중 명령이 31건에서 43건으로 늘었다. 초기 휴식만 변경한 조건은 미학습 오수락이 늘었다. 독립 기록에서 동작 시작 전 명령과 일상 오입력까지 검증한 뒤 적용 여부를 재검토한다. 공통 제어기 기본 동작과 실제 입력 잠금은 유지한다.

### 2026-12-27 · 연속 EMG 판정과 한 번만 보내는 명령

[연속 제어기](../firmware/components/gesture_mapper/continuous.hpp)는 100 ms 간격으로 겹치는 창에서 얻은 판정에만 쓴다. 탭·다이얼처럼 이미 구분된 이벤트와 필기 입력에는 적용하지 않는다. 현재는 [오프라인 재생](../research/uci-continuous.md)에서만 사용한다.

시작·초기화 후 휴식 3회가 연속으로 확인될 때까지 명령을 막는다. 판정 거부는 휴식으로 세지 않는다. 동작을 유지하면 시간 경과만으로 같은 명령을 반복하지 않는다. 판정 시각이 중복되거나 간격이 어긋나면 이전 상태를 버린다. 이후 장치에 통합할 때 잠금·연결 해제·소스 변경 시에도 상태를 지워야 한다. 제어기가 휴식을 확인해도 별도 사용자 입력 잠금은 풀리지 않는다.

기본 방식은 명령 사이에 휴식을 요구한다. 후속 연구에서는 최근 12회 중 8회 이상 확인하면 다른 동작으로 곧바로 전환하는 방식을 비교 기준으로 둔다. 미표시 구간의 조기 출력이 줄었지만 70% 목표에서 360구간 중 150개를 놓쳤다. 기준을 80%로 바꾸면 미학습 오수락이 12건에서 25건으로 늘어 제품 기준은 보류했다.

### 2026-12-27 · 미학습 제스처 거부 기준

기존 개인별 반경을 적용한 500 ms 시험에서 등록 동작 3,008건 중 926건이 무출력이었다. [공개 실측 평가](../research/uci-gestures.md)에서는 8채널 로그 특징의 공통 세기를 줄이고 가까운 두 동작까지의 거리로 거부 기준을 정했다. 사용자의 첫 기록은 본인 등록 기준에만 쓰고, 공통 기준은 다른 30명으로 정한 뒤 6명씩 평가했다.

미학습 오수락을 우선 줄이는 후속 실험에는 500 ms·등록 정답률 70% 보정 목표를 쓴다. 80% 목표는 정상 입력 누락을 줄이는 비교 조건으로 남긴다. 이 결정은 [Mac 오프라인 분석](../tools/benchmark/uci_rejection.py)에만 적용한다. 실제 Neural Band에서 재착용·동작 전환·일상 동작의 오수락과 누락을 측정한 뒤 제품 적용 여부를 결정한다.

### 2026-12-27 · 필기 결과의 모델 언어 확인

한글과 영어 모델은 클래스 번호 0~23을 서로 다른 문자에 쓴다. [교차 시험](../research/cross-language.md)에서 영어 결과 번호를 한글 요청에 의도적으로 전달했을 때 720건 중 255건이 한글 초안을 바꿨다. [입력 제어기](../firmware/components/input_controller/controller.hpp)의 `beginCapture`와 `review` 양쪽에 모델 언어를 명시하도록 변경했다. 현재 요청의 언어가 다르면 그 요청을 폐기한다. 이전 요청의 결과는 새 요청을 무효화하지 않는다.

영어를 선택한 상태에서 실제로 어떤 글자를 쓰려 했는지는 이 검사로 알 수 없다. 사용자가 초안을 확정하고 호스트 배열을 확인하는 절차를 유지한다. 다른 언어를 추가하거나 사용자별 실측 자료로 언어 자동 판별을 검토할 때는 모델별 교차 수락과 정상 입력 거부를 함께 측정한다.

### 2026-12-27 · 밴드 제스처 수신과 출력 분리

기존 가상 밴드는 제스처를 해석하는 도중 키를 출력해 같은 수신 버퍼 뒤쪽의 구독 거절이나 오류를 반영할 수 없었다. [InputSession](band.md#제스처-수신과-입력-잠금)은 파싱이 끝난 뒤 별도 호출에서만 제스처를 실행한다. 필기의 기존 EMG 큐는 유지한다. 제스처 큐 8개는 호스트 시험용 초기값이다. 실제 동시 연결에서 최대 적재량과 지연을 측정한 뒤 조정한다.

연결마다 바뀌는 세션 번호와 입력을 켤 때마다 바뀌는 활성화 회차를 함께 확인한다. 같은 밀리초에 재활성화해도 그 전에 시작한 프레임의 센서 입력은 폐기한다. 프레임 검증과 순번 갱신은 계속해 중복 수신을 막고, 구독 거절은 항상 처리한다.

### 2026-12-27 · 수동 Key test의 순서와 잠금

보드 루프와 웹 어댑터가 각각 여섯 번째 키를 세고 잠그면 호스트 시험에서 실제 종료 조건을 놓칠 수 있다. [Controller](../firmware/components/input_controller/controller.hpp)의 `nextTestKey(now)`가 한 번에 한 키의 누름과 해제를 시도한다. 기본판은 `123456`, 한국어판과 웹은 `ㅎㅏㄴㄱㅡㄹ` 순서다. 호출부는 임의 문자를 지정할 수 없다. 별도로 선택하는 단일 동작은 기존 `testAction`을 유지한다.

두 리포트가 모두 성공해야 한 단계 진행한다. 마지막 쌍에서 즉시 잠그고 화면에 6/6을 남긴다. 30초 제한은 활성 상태에만 적용한다. 취소·실패·구독 변경 시 진행을 지우고 다음 활성화는 항상 처음부터 시작한다. 웹과 호스트 시험은 가상 출력만 쓴다. 실물에서 키 해제 누락이나 화면 표시 지연이 관찰되면 무선 전송과 표시 시점을 각각 재검토한다.

### 2026-12-27 · 기존 설계와 근거

| 결정 | 이유와 영향 | 다시 검토할 때 |
| --- | --- | --- |
| Mac에서 학습하고 StickS3에서 인식해 표준 HID로 보낸다. | iPhone과 호환 TV에서 전용 앱 없이 사용하기 위해서다. 기본판과 한국어 자산을 분리하며 USB 모델 저장만으로 입력을 켜지 않는다. | 호스트별 지원 기능과 보드의 추론 지연·전력·메모리를 측정한 뒤 |
| 밴드 수신과 호스트 출력을 독립적으로 잠근다. | [채널 개설 성공](band.md)만으로 신원과 구독을 보장할 수 없다. 밴드 입력은 신뢰와 구독을 확인한 세션에만 허용한다. 수동 Key test는 밴드 없이 호스트 인증·키보드 구독·사용자 활성화를 따로 확인한다. | 실제 세션 수명과 재접속 순서를 확인한 뒤 타임아웃과 복구 정책을 조정할 때 |
| 필기 언어를 명시적으로 선택하고 초안 확정과 호스트 입력기 확인을 분리한다. | [합성 교차 시험](../research/cross-language.md)에서 영어 분류기가 한글 특징 468/720건을 수락했다. 분류 결과로 언어를 바꾸지 않고 [전환 요청 후 확인](multilingual.md)까지 본문을 보류한다. | 같은 작성자의 재착용 후 양방향 교차 수락·정상 거부와 실제 입력기 동작을 확인한 뒤 |
| 500 ms 고정 구간은 G5M, 활동 경계 구간은 G5S로 평가한다. | 특징을 만드는 시간 기준이 다르다. G5P는 G5S 개인화에만 사용한다. 합성 결과와 공개 전완 제스처 실측은 Neural Band 필기 성능으로 환산하지 않는다. | 독립적으로 경계를 표시한 실제 밴드 세션에서 누락·오분할·오인식·지연을 비교할 때 |

## 경계

| 입력 | 처리 | 출력 |
| --- | --- | --- |
| StickS3 A/B 버튼 | [펌웨어 제어 루프](../firmware/main/main.cpp), [보드 초기화](../firmware/components/hardware/sticks3.hpp) | 대기, 매핑 편집, 수동 시험, 화면 |
| BLE 호스트 | [NimBLE GATT 서버](../firmware/components/bluetooth_hid/radio.c), 본딩·암호화·구독 확인 | 키보드 8바이트, 마우스 4바이트, 소비자 제어 2바이트 |
| 밴드 후보 | [수동 탐색과 명시적인 채널 진단](band.md) | 후보 수, GATT·PSM·CoC 상태. 신원 확인은 별도로 필요 |
| 모의 밴드 | [연결 상태](../firmware/components/neural_band/link.hpp), [매핑](../firmware/components/gesture_mapper/mapping.hpp), [입력 게이트](../firmware/components/input_controller/controller.hpp) | Mac의 리포트 로그 |
| 확인된 형식의 신호 | [안쪽 메시지 파서](../firmware/components/neural_band/emg_frame.hpp), [고정 구간 특징](../firmware/components/emg_processor/window.hpp), [정수 추론](../firmware/components/inference_engine/cnn.hpp) | Mac 재생 검사, 별도 펌웨어의 합성 진단 |

화면은 길이 1의 FreeRTOS 큐에서 가장 최근 상태를 받아 별도 태스크에서 그린다. 화면 갱신 상한은 약 6.7 Hz다. 입력이 잠겨 있고 페어링·스캔 중이 아니면 유휴 15초에 밝기를 낮추고 30초 뒤 백라이트가 꺼진다. [화면 버퍼와 유휴 정책](resources.md)을 참고한다. 첫 버튼은 깨우기에만 쓴다. CPU 주파수 정책은 80~240 MHz이고 Wi-Fi를 시작하지 않는다. Light Sleep과 코어 고정은 실측 후 결정한다.

[ESP-IDF NimBLE](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/bluetooth/nimble/index.html)와 SDK의 [동시 역할 예제](https://github.com/espressif/esp-idf/tree/v5.5.4/examples/bluetooth/nimble/ble_gattc_gatts_coex)를 기준으로 양쪽 역할, 최대 연결 2개, CoC 채널 1개를 설정했다. GATT 역할 동시 지원만으로 밴드의 L2CAP 채널, 인증과 처리량을 보장할 수 없다. 밴드용 어댑터는 채널 진단 후 연결을 종료한다. 보안 세션과 공통 수신부의 실물 연동은 남아 있다. 실제 수신 경로에는 인증 완료 후 세션별 큐, 넘침 감지, 윈도 무효화, 재연결과 중단 처리가 더 필요하다. 8채널 × 16비트 × 2,048 Hz일 때 신호만 초당 32,768바이트다.

[HID over GATT](https://www.bluetooth.com/specifications/specs/hid-over-gatt-profile-1-0/)와 [USB HID Usage Tables](https://www.usb.org/hid)를 참고했다. 보고서 모드에서 Report Reference로 종류를 식별한다. 언어 변경 후보는 Ctrl+Space 또는 LANG1이며 호스트 레이아웃을 읽지 못한다. 수신 측에서 한글 두벌식을 선택한다. 장치가 HID 알림을 큐에 넣어도 앱에서 문자로 처리됐다는 보장은 없다. 부팅·세션 변경·모드 변경·전송 오류 뒤에는 다시 활성화해야 한다. 이전 기기 본딩을 자동 삭제하지 않는다.

## 한글 조합

[조합기](../firmware/components/hangul_input/composer.hpp)는 자모 이력을 보관해 겹받침 이동과 쌍자음 입력 경로를 구분한다. [초안 모드](hangul.md)에서 확정한 문장은 두벌식 키로 변환하고 재조합 결과를 대조한다. 가상 iPhone은 별도 JavaScript 조합기로 HID 바이트를 해석한다. 실물 Writing 모드의 버튼 연습은 화면만 사용한다.

## 신호와 학습

기존 Android 한글 기능의 입력은 밴드가 계산한 100개 점수다. 여기서는 Kinesis가 관찰한 8채널 ADC 표본을 가정한다. 배치 간격 7,000~8,600 µs는 초기 허용 범위다. 설정 불일치, 순번 누락, 상수 신호를 거부한다. ADC 전압 환산과 실제 필기 구간 판별은 아직 검증하지 않았다. [활동 검출기](../research/emg.md)는 연속 패킷의 필터 출력과 원본 변화량으로 활동 후보를 찾는다. [CNN·TCN 비교](../research/models.md)는 공통 500 ms 고정 구간을 사용한다.

64개 패킷을 8개 시간 구간으로 나누고 채널마다 연속 표본 차이의 절댓값을 합산한다. 가장 큰 값으로 정규화한 8×8 특징을 사용한다. 기준 CNN과 경량 TCN의 가중치와 입력은 INT8, 누적은 32비트다. 전용 C++ 구현을 선택해 작은 기준 모델을 Python과 직접 비교할 수 있다. DSP·TFLite Micro·ESP-DL은 아직 추가하지 않았다. Engine 인터페이스로 교체할 수 있다. 1·2위 점수 차는 보정된 신뢰도가 아니다.

[연속 필기](../research/continuous.md)는 활동 시작과 끝에 맞춰 구간을 나누고 G5S 전용 특징을 만듭니다. 수신 처리기는 큐에 패킷을 넣고 호출자가 별도로 연산을 진행합니다. 현재 이 경로는 가상 밴드에서 실행하며 실측 스마트폰 전송은 연결하지 않았습니다. 진단 이미지의 연속 필기 자가 검사는 무선 초기화 전에 별도 초안에서 수행합니다.

## 의존성과 참고 소스

| 확인한 버전 | 적용과 라이선스 |
| --- | --- |
| [ESP-IDF v5.5.4](https://github.com/espressif/esp-idf/releases/tag/v5.5.4) | 7355072, Apache-2.0 중심. 포함된 서브모듈·바이너리는 각 고지 별도 확인 |
| [M5Unified](https://github.com/m5stack/M5Unified/tree/9aac9ffe76ad186583d9a155dc45bb98e551976c) · [M5GFX](https://github.com/m5stack/M5GFX/tree/7b6f7d104c910a924e679af249334c17f8d132c3) | 0.3.2, MIT. SDK 빌드에 사용. [M5PM1](https://github.com/m5stack/M5PM1/tree/315d2899c863ae34b59197392b9f4c59490751ef) MIT는 대조용. 배포 전 내장 한글 폰트와 제3자 고지도 확인 |
| [Kinesis](https://github.com/callbacked/kinesis/blob/5c78485f48c0758e2ce46ee11d3aaa070d827b75/Sources/KinesisCore/EMGReadings.swift) | MIT. 밴드 상태와 신호 형식 참고. Swift 런타임 의존성 없음 |
| [Air Gestures 원본](https://gitlab.com/896kb/air-gestures/-/tree/6cad0d42d76b7d4b6c5572ed5c52213d95d1be28) · [미러](https://github.com/896kb/air-gestures/tree/6cad0d42d76b7d4b6c5572ed5c52213d95d1be28) | MIT. 확인 시 양쪽 HEAD가 일치했다. link.rs와 semg 테스트에서 구독, 오류와 누락 처리 참고 |
| [Generic Neuromotor Interface](https://github.com/facebookresearch/generic-neuromotor-interface/tree/4fdef8fa6b9f95528ff600c4c55943ae481fa2a4) | [CC BY-NC 4.0](https://github.com/facebookresearch/generic-neuromotor-interface/blob/4fdef8fa6b9f95528ff600c4c55943ae481fa2a4/LICENSE). 훈련 구성과 시계열 구조만 조사. 코드, 가중치, 데이터 미포함 |
| [meta-neural-py 0.1.0a1](https://pypi.org/project/meta-neural-py/0.1.0a1/) | MIT, 실험판. Mac 수집 선택 의존성. 센서 이벤트와 기존 등록만 사용 |
| [PyTorch](https://github.com/pytorch/pytorch/blob/v2.10.0/LICENSE) · [NumPy](https://github.com/numpy/numpy/blob/v2.4.2/LICENSE.txt) | BSD 계열. Mac 학습·검증용. 세부 버전은 [잠금 파일](../tools/macos-py312.lock)에 기록 |

참고한 공개 소스는 확인 당시의 버전을 기록했다. 상용 배포 전에는 SDK, 하위 패키지와 자료별 고지·이용 조건을 다시 확인한다.
