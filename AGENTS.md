# StickS3 개발

이 폴더의 문서와 명령은 ./ 기준이다. 진행 전 README.md와 development/status.md를 읽고 변경 후 진행 상태, 재현 명령과 실기기 대기 항목을 갱신한다.

새 대화에서는 development/design.md와 development/device-checks.md, 최근 커밋과 미커밋 변경도 대조한다. 개발을 마칠 때 development/status.md 상단에 다음 작업과 완료 기준을 갱신한다. 주요 설계 결정은 development/design.md에 날짜·이유·영향·재검토 조건을 기록하고 제안과 채택을 구분한다. 실물 결과는 development/device-checks.md에 측정 환경과 함께 남긴다.

- firmware/는 ESP-IDF 프로젝트다. 보드와 BLE에 종속되지 않는 로직은 firmware/components/에 두고 Mac 테스트와 같은 코드를 사용한다. 드라이버는 hardware/ 계층에 격리한다.
- 호스트 도구는 tools/, 통합 테스트는 tests/, C++ 테스트는 firmware/tests/에 둔다. SDK는 .tools/, 결과는 .build/와 firmware/build/에 한정한다.
- 최소 검증은 ./scripts/test.sh 이다. 장치 코드를 바꾸면 ./scripts/idf.sh build, 모델을 바꾸면 ./scripts/diagnostic.sh 도 실행한다. 기기 없이 flash나 monitor를 실행하지 않는다.
- BLE 광고를 찾은 상태, 연결, 신뢰 확인, 실제 구독을 분리한다. 합성 입력은 실제 HID를 작동시키지 않는다. 부팅, 모드 변경, 연결 실패 뒤 입력은 꺼져 있어야 한다.
- 실물 키나 계정 토큰을 요청하거나 Git에 저장하지 않는다. 명시적 동의 없이 밴드 등록, 소유권 이전, 초기화, 기존 페어링 삭제를 하지 않는다. 인증이 확인되지 않으면 수집을 중단한다.
- 합성 자료와 실측 자료를 섞지 않는다. 사용자별 원시 데이터, 파생 모델, 리포트, 그래프는 로컬에서만 관리한다. 라이선스와 측정 환경을 기록한다.

- 전체 자동 검증은 `./scripts/verify.sh`다. 호스트·브라우저, SwiftUI, 세 펌웨어 빌드와 패키징의 재현 절차는 development/automation.md에 있다. GitHub Actions 진입점은 저장소 루트 .github/workflows/esp32.yml이며 나머지 코드는 ./ 안에 둔다.
- 고정 500 ms 모델과 활동 경계 기반 모델을 분리한다. G5M은 고정 구간, G5S는 연속 필기에 쓴다. 학습·보정·평가 간 사용자·출처·세션 분리와 예상하지 못한 입력의 차단 검사를 유지한다.
- 가상 시간 시험, 실제 경과 시간, 실물 측정 결과를 구분한다. 실물 검증 기록은 development/device-checks.md와 대조한다. 합성 신호와 시험용 키 출력은 실제 무선 전송 경로에 연결하지 않는다.
