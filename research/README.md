# Research

[Home](../README.md) · [Development](../development/README.md)

This is the experiment record. The test fixtures assign patterns to labels. Success measures pipeline consistency under those assumptions. It cannot establish how well people write with a band.

| Question | Method and evidence | Open question |
| --- | --- | --- |
| Can a signal survive packet loss and movement? | [EMG processing](emg.md), [wear shifts](wear.md), [BLE load](ble-load.md) | Real noise and radio contention |
| Where does one stroke end? | [Continuous input](continuous.md), [irregular patterns](irregular.md), [boundary detection](boundary.md) | Boundaries in unscripted handwriting |
| Can a model adapt to one writer? | [Habits](habits.md), [online adaptation](live-profile.md), [feedback](feedback.md) | Accuracy after refitting the band on another day |
| How do scripts interact? | [English](english.md), [Korean correction](correction.md), [mixed input](../development/multilingual.md) | Layout switching on real hosts |

[Can the English classifier reject Korean strokes?](cross-language.md) compares shared and distinct synthetic channel patterns.

## Public recordings

[Personalization and unseen gestures](uci-gestures.md) uses two recordings per person from UCI 481. The [grouped evaluation](../tools/benchmark/uci_rejection.py) calibrates rejection on 30 participants and evaluates six others in each fold. This offline benchmark measures static forearm gestures separately from the synthetic handwriting experiments.

[Continuous gesture replay](uci-continuous.md) follows the full recording clock and measures duplicate commands, missed gestures, transitions and time to the first correct command. Unlabelled intervals are scored separately.

[Missed gestures and latency](uci-latency.md) breaks down missed commands by gate state and compares first correct command times on matched intervals. It tests initial rest detection and vote strength separately and together.

[Early commands](uci-early.md) compares commands in unlabelled intervals with the preceding and following gestures. It evaluates how waiting for more evidence affects response time, missed commands and acceptance of unseen gestures.

[Gesture confusion and rejection](uci-confusion.md) compares errors on the same recordings with and without each gesture registered. It tests a channel correlation check across participant splits.

[Wrist flexion and ulnar deviation](uci-wrist.md) compares relative channel strength with personal and group references. It tracks mistaken commands and lost correct inputs separately for full and partial registration.

## Reproduce a controlled trial

Run `./scripts/english.sh` from the project root. It generates 230 training segments, 92 evaluation segments and 46 replay segments in separate synthetic sessions. The same C++ classifier runs on the host and in firmware. Inspect the [generator](../firmware/components/diagnostics/stroke_fixture.hpp), [training algorithm](../tools/model_training/english.py) and [regression tests](../tests/test_english.py).

Use separate writers and sessions as appropriate for each study. Report accepted errors, rejections and unknown inputs separately. Record hardware, placement, session split and model version with every real measurement. Keep private data out of Git. [Benchmark code](../tools/benchmark/) and [diagnostic fixtures](../firmware/components/diagnostics/) support the experiments.

## Detailed notes in Korean

- [착용 위치 자동 보정과 필기 외 동작 차단](alignment.md)
- [BLE 동시 연결 부하 시험](ble-load.md)
- [AI 자모 경계 검출](boundary.md)
- [연속 필기 실험](continuous.md)
- [오프라인 한글 문맥 교정](correction.md)
- [EMG 신호 처리와 활동 구간 검출](emg.md)
- [영문·숫자·기호 필기 학습](english.md)
- [오인식 자모를 확인하고 다시 학습하기](feedback.md)
- [개인별 연속 필기 학습](habits.md)
- [비정형 필기 실험](irregular.md)
- [실시간 속도 적응과 착용 위치 재보정](live-profile.md)
- [한글 자모 인식 모델 비교](models.md)
- [같은 채널로 이어지는 자모 구분](shared.md)
- [가상 EMG 착용 실험](wear.md)
