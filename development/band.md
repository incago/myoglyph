# 뉴럴밴드 통신 모듈

현재 실물용 코드가 하는 일은 **버튼으로 요청한 BLE 연결과 L2CAP 채널 개설 시험**까지다. 구독과 센서 수신은 가상 밴드로 검증했다. 두 경로 사이에 StickS3용 등록·인증과 보안 세션 처리가 남아 있다.

## 기기 없이 시험하기

`./`에서 다음 명령을 실행한다. [웹 시뮬레이터 빌드](../simulator/README.md)에는 WASI SDK가 필요하다.

```sh
./scripts/test.sh
printf 'connect\nmode 1\narm\nindex\nreject\narm\nindex\nconnect\narm\ndrop\nwait 1000\nquit\n' | .build/sim
./scripts/simulator.sh
node simulator/core-test.cjs
node simulator/browser-test.cjs
```

- 터미널에서 첫 `index`만 가상 Space 키를 누르고 뗀다. `reject`로 구독이 거절되면 `arm`을 해도 전송되지 않는다. 마지막 줄은 `LOCKED | band on | hid on | sent 1`로 끝난다.
- 웹에서는 **시뮬레이션 설정 → 밴드 구독 거절 시험**을 누른다. 밴드 스위치로 다시 연결해도 잠금은 유지된다. 일시 끊김 시험은 1초 후 자동으로 다시 연결한다.
- 설정에 표시되는 DataX 프레임 수에는 구독 응답이 포함된다. 기본 자모 한 번은 64개 EMG 프레임이다. **다음 필기 패킷 1개 누락**을 켜고 자모를 누르면 63개만 도착하고 해당 구간의 추론은 거부된다. 새 세션은 누적 수치를 초기화한다.
- [진단 이미지](../scripts/diagnostic.sh)는 무선 초기화 전 별도 카운터로 [구독·분할·중복·세션 종료 검사](../firmware/components/diagnostics/band_check.hpp)를 실행한다. 실물 로그에서 `DataX pass`를 확인해야 한다. 합성 신호를 기기 HID로 보내는 경로는 없다.

## 실물용 채널 진단

[밴드용 NimBLE 코드](../firmware/components/hardware/band_probe.c)는 휴대폰 HID와 다른 연결 핸들과 콜백을 쓴다. Standby에서 B를 길게 누르면 10초 동안 연결 가능한 광고 중 FEB8 또는 이름 접두어가 맞는 후보를 찾는다. 주소를 로그나 NVS에 기록하지 않는다.

| 화면 | 의미와 조작 |
| --- | --- |
| NONE / MULTIPLE | 후보가 없거나 여러 개다. 연결하지 않는다. |
| FOUND? | 후보가 하나다. 광고만으로 신원을 확인할 수 없다. 본인 밴드로 시험할 때만 15초 안에 B를 다시 길게 누른다. 그대로 두면 후보를 잊는다. |
| LINK / GATT / PSM / CoC | 연결 후 FEB8에서 특성 `2d41da7c-82b6-42aa-b34e-e2e01df8cc1a`를 읽는다. 2바이트 리틀엔디언 값이 128~255일 때만 LE Credit Based 채널 개설을 요청한다. |
| CoC OK | 채널이 열렸고 시험 연결을 종료했다. 인증과 센서 구독은 아직 수행하지 않았다. |
| NO FEB8 / NO PSM / CoC FAIL | 서비스 검색, 특성 읽기 또는 채널 개설 단계에서 중단했다. 밴드가 보안 연결을 요구하면 이 시험이 실패할 수 있다. |
| TIMEOUT / FAILED | GATT·채널 대기 시간 초과, 연결 실패 등이다. 실물 시험 중에는 기존 연결 상태와 표시를 함께 기록한다. |

진단은 앱 메시지를 송신하지 않는다. 수신 SDU는 해석하지 않고 반환한다. 밴드 등록, 소유권 변경, 자동 재연결, 본딩 삭제를 수행하지 않는다. 실물 점검 순서는 [검증표](device-checks.md)를 따른다.

## 가상 밴드와 공통 수신부

[가상 밴드](../tools/simulator/virtual_band.hpp)가 신뢰 확인 결과를 모의하고, [Stream](../firmware/components/neural_band/stream.hpp)이 구독 요청과 응답을 처리한다. [DataX](../firmware/components/neural_band/datax.hpp)는 **인증을 마치고 레코드 패딩까지 제거한 바이트**만 받는다. BLE 수신 버퍼를 직접 전달하면 안 된다.

1. 세션마다 새 epoch를 부여한다. 인증 성공 후 `begin`이 채널 열기와 구독 요청을 반환한다. 구독 응답의 요청 번호 3, 성공 상태, 필수 플래그 3·6·8이 모두 맞아야 Streaming이 된다. 원시 EMG 형식은 별도로 확인해야 한다.
2. `receive`는 조각난 헤더와 본문, 한 번에 도착한 여러 프레임, 같은 채널에서 생략된 타입을 처리한다. 저장 한도는 헤더 포함 프레임당 1,024바이트와 세션당 타입이 지정된 채널 16개다. 초과하거나 메시지 구조가 잘못되면 입력을 차단한다. 알 수 없는 메시지는 건너뛴다.
3. 제스처는 검지와 중지의 탭·두 번 탭·홀드와 엄지 네 방향을 처리한다. 검지·중지 홀드는 하나의 매핑을 공유한다. 합성 표시, 순번 중복·역행, 원본과 파생 이벤트의 180ms 내 중복을 걸러낸다. 핀치와 다이얼은 시뮬레이터에서 매핑만 시험한다.
4. 자이로는 부호 있는 16비트 3축, 자세는 제곱합 0.9~1.1인 유한한 float 4개를 읽는다. 배터리는 별도 질의 응답에서 0~100%를 읽는다. 웹 배터리 슬라이더는 독립적인 가상 값이다. EMG는 2,048Hz, 8채널, 16비트, 한 배치 16표본, 인코딩 0만 허용한다.
5. 수신이 없을 때도 호출자가 `poll`을 주기적으로 호출해야 구독 대기 3초, 미완성 프레임 1초 제한이 적용된다. [BandLink](../firmware/components/neural_band/link.hpp)는 일시 장애에 1·2·4·8·16초 간격으로 재시도를 예약한다. 인증·구독 거절은 차단 상태로 남는다. 재연결 후에는 다시 활성화해야 한다. [반복 단절과 장애 복구](recovery.md)에서 재시도 횟수와 시간 제한을 확인한다.

## 제스처 수신과 입력 잠금

[InputSession](../firmware/components/input_controller/band_session.hpp)은 제어기와 같은 태스크에서 실행한다. 현재 [가상 밴드](../tools/simulator/virtual_band.hpp)가 사용한다. 보드의 BLE 콜백에서 이 객체를 직접 호출하지 않는다. 실제 통신 계층에서 인증을 마친 데이터를 세션 번호와 함께 제어 태스크로 넘기는 작업은 남아 있다.

1. 신뢰가 확인된 연결의 `Subscribing` 단계에서 `begin`으로 요청을 만든다. 성공 응답 전에는 제스처를 무시한다. 구독이 완료돼도 사용자가 직접 활성화해야 한다.
2. `receive`는 제스처를 도착 순서대로 최대 8개 보관한다. EMG는 기존 센서 처리기로 전달한다. 한 번의 수신에서 정상 제스처 뒤에 손상된 프레임이나 거절 응답이 발견되면 앞선 제스처까지 폐기한다.
3. 입력 중단과 연결 상태를 먼저 처리하고 `pump`로 제스처 한 개를 꺼낸다. 입력 활성화 회차와 세션이 일치해야 한다. 지연은 첫 조각의 수신 시각부터 계산하며 200 ms를 넘으면 해당 제스처를 거부한다. 수신이 없을 때도 `poll`을 호출한다.
4. 아홉 번째 제스처가 들어오면 대기열과 초안·미전송 키를 비우고 잠근다. 구독은 유지되지만 다시 활성화해야 한다. 일시 단절은 `lost`, 신뢰 상실은 `revoke`로 처리한다. 둘 다 수신을 닫으며 신뢰 상실 시 자동 재시도를 차단한다. 이전 세션의 지연된 호출은 새 연결에 영향을 주지 않는다.

[호스트 회귀 시험](../firmware/tests/band.cpp)은 `./scripts/test.sh`에 포함된다. 메모리 검사까지 실행하려면 저장소 루트에서 다음을 실행한다.

```sh
mkdir -p .build
c++ -std=c++17 -Wall -Wextra -Werror -Ifirmware/components \
  -fsanitize=address,undefined -fno-sanitize-recover=all \
  firmware/tests/band.cpp -o .build/band-san
.build/band-san
```

메시지 형식은 [선행 구현과 공개 자료](design.md)를 대조했다. 다른 프로젝트의 런타임이나 SDK를 연결하지 않는다. [호스트 테스트](../firmware/tests/band.cpp)는 합성 바이트를 사용한다. 실제 펌웨어별 채널·순번 규칙, 프레임 한도와 시간 제한의 적합성은 미확인이다.
