# M5Stack StickS3 K150

[공식 핀맵 및 전원 안내](https://docs.m5stack.com/en/core/StickS3)와 [M5Unified 버튼 구현](https://github.com/m5stack/M5Unified/blob/9aac9ffe76ad186583d9a155dc45bb98e551976c/src/M5Unified.inl), [전원 드라이버](https://github.com/m5stack/M5Unified/blob/9aac9ffe76ad186583d9a155dc45bb98e551976c/src/utility/Power_Class.inl)를 대조했다. 실제 보드에서는 아직 확인하지 않았다.

| 장치 | 배선 또는 설정 |
| --- | --- |
| ESP32-S3-PICO-1-N8R8 | 8 MB 플래시, 8 MB Octal PSRAM |
| ST7789P3 LCD | MOSI 39, SCK 40, DC 45, CS 41, RST 21, 백라이트 38. 기본 135×240, 가로 240×135로 사용 |
| 버튼 A / B | GPIO 11 / 12, 누르면 Low. 길게 누르기는 900 ms |
| M5PM1 / BMI270 | SDA 47, SCL 48. 주소 0x6E / 0x68 |
| USB-C | USB Serial/JTAG 로그. USB HID는 미구현 |
| 배터리 | 250 mAh. 표시값은 전원 드라이버의 추정치 |

[보드 초기화](../firmware/components/hardware/sticks3.hpp)에서 M5Unified가 내부 버스를 설정하고 StickS3의 M5PM1을 사용한다. 외부 5V 출력, 내부 마이크·스피커·IMU·RTC 초기화를 끄고 전원 버튼은 기본 동작에 맡긴다. 실제 회로의 소비전류와 잔류 전압은 측정 전이다. 처음에는 USB-C만 연결한다. 외부 5V 공급은 반드시 공식 EXT_5V_EN 안내를 확인한 뒤 검토한다.
