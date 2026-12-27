# MyoGlyph

**From muscle signals to digital text.**

[![Build and tests](https://github.com/incago/myoglyph/actions/workflows/esp32.yml/badge.svg)](https://github.com/incago/myoglyph/actions/workflows/esp32.yml)
[한국어 안내](README.ko.md) · [Language support](languages/README.md) · [Development](development/README.md) · [Research](research/README.md)

## Why MyoGlyph?

**I started MyoGlyph because I wanted to use the Meta Neural Band across apps on my iPhone and smart TV, just like a Bluetooth keyboard.**

On a Mac, Linux computer or Android device, compatible software such as [Kinesis](https://github.com/callbacked/kinesis) for macOS or [Air Gestures](https://band.896.ro/) for Linux and Android can interpret band gestures directly. With that software, you don't need an extra device.

What if the device you want to control accepts a Bluetooth keyboard but has no software to translate the band's signals into system-wide input? That's where a separate bridge comes in. **MyoGlyph runs on an M5Stack StickS3 (ESP32-S3)** and aims to turn gestures and handwriting into standard Bluetooth Human Interface Device (HID) reports. The receiving device only needs to support the relevant keyboard or mouse functions.

**Planned setup** · No MyoGlyph app required on the receiving device.

![Meta Neural Band sends muscle signals and gestures to a StickS3 running MyoGlyph, which converts them into Bluetooth HID input for an iPhone or compatible smart TV.](docs/images/myoglyph-bridge.svg)

The goal is to write on a desk to enter a search term on a TV or use a finger gesture to scroll on a phone. A Mac handles training and setup. Everyday recognition would run locally on the bridge without a cloud service.

> **Pre-hardware prototype.** You can train a model on synthetic signals, inspect its predictions and try an offline simulator today. The StickS3 firmware builds, but the band probe closes the channel after testing it. Live band authentication, sensor subscriptions and end-to-end wireless typing remain open. No human handwriting accuracy or battery life has been measured.

## Try it without hardware

On macOS or Linux, start with Git, Python 3.12 and a C++17 compiler. This example uses the Python standard library and compiles the C++ classifier locally.

```sh
git clone https://github.com/incago/myoglyph.git
cd myoglyph
./scripts/english.sh
python3 tools/lab.py recognize --english --mock --writer demo \
  --model .build/fixture/model.g5e --labels 'test-2@3!'
```

Look for `"preview": "test-2@3!"` on the final line. The labels tell the simulator which synthetic strokes to generate. The classifier receives features extracted from those signals. All output stays in the terminal.

### Explore the signal and the keyboard

To build the [browser simulator](simulator/README.md), install the training dependencies and WebAssembly toolchain once. The first build downloads tools and prepares small synthetic models.

```sh
python3.12 -m venv .venv
.venv/bin/python -m pip install -r tools/requirements.txt
./scripts/setup-wasm.sh
./scripts/simulator.sh
```

Open `.build/StickS3.html` directly in a browser. It runs offline without Bluetooth permission. Select **‘한글’ 입력 시연** (Korean demo) to watch six predictions compose into **한글** on a virtual phone. Try a packet gap or disconnect and inspect the input lock. Simulated keystrokes stay inside the page.

## How the bridge is designed to work

```mermaid
flowchart TD
    Band["Meta Neural Band"] -.->|Live stream pending| Bridge["M5Stack StickS3"]
    Sim["Virtual band"] --> Core["Shared C++ processing"]
    Bridge -.-> Core
    Core --> Gestures["Gesture mapping"]
    Core --> Writing["EMG filtering and stroke detection"]
    Writing --> Model["Local recognition and text composition"]
    Model --> Gate["Input lock and host layout checks"]
    Gestures --> Gate
    Gate --> Preview["Virtual phone"]
    Gate -.->|Hardware validation pending| Host["Bluetooth HID host"]
```

The [board](hardware/README.md) is an ESP32-S3 with 8 MB flash and 8 MB PSRAM. The target uses two BLE roles at once, central for the band and peripheral for the host. A Bluetooth connection alone never authorizes input. The first planned hardware test uses six manually triggered number-row keys with the band disconnected.

| Component | What you can do now | What still needs hardware |
| --- | --- | --- |
| [MyoGlyph Firmware](firmware/) | Build the board UI, BLE probe, HID reports and USB model storage | Check the display, pairing, key release, simultaneous connections and power |
| [MyoGlyph Studio](tools/trainer/README.md) | Train and compare Korean models locally on macOS. Use the [CLI](research/english.md) for English | Collect repeat sessions from a wearer and test after refitting |
| [MyoGlyph Manager](tools/manager/README.md) | Use a virtual device to inspect settings, transfer models and test rollback | Verify USB writes, reboot persistence and recovery on the board |
| [Simulator](simulator/) | Run shared C++ code via WebAssembly, inspect waveforms and inject faults | Compare simulated timing and noise with measurements |

## Choose a firmware edition

Run these commands from the repository root. The [SDK setup](development/README.md) needs network access and several GB of disk space. The commands build locally and do not flash a device.

| Edition | Command after `./scripts/setup-idf.sh` | Contents |
| --- | --- | --- |
| Base | `./scripts/firmware.sh base` | English device UI, manual key test and diagnostics. No selected writing language, personal weights, Korean font or dictionary |
| Korean | `./scripts/firmware.sh ko` | Adds a Korean font, two-set keyboard mapping, correction data and a local mixed-language exercise |
| Research | `./scripts/diagnostic.sh` | Synthetic signal and model checks for development. Requires the training environment above |

Korean assets currently require a separate firmware build. USB model transfer supports storage and evaluation. Installing a model does not activate live typing. Japanese and independently installable language packs are planned. The Mac apps, simulator controls and detailed lab notes are mostly in Korean.

## What the experiments measure

| Format | Purpose | Experiment |
| --- | --- | --- |
| G5M | Fixed 500 ms samples | [Compare quantized CNN and TCN models](research/models.md) |
| G5S | Strokes segmented by activity | [Test continuous writing and missing pauses](research/continuous.md) |
| G5P | Personal profile for G5S | [Compare predictions before and after adaptation](research/habits.md) |
| G5E | 26 letters, 10 digits and 10 punctuation marks | [Train a 3,126-byte model](research/english.md) |

The English demo recognized 92 of 92 synthetic test strokes after training on 230. A separate [cross-language experiment](research/cross-language.md) showed why this result has limits. The English classifier accepted 468 of 720 synthetic Korean strokes when given their features directly. Both generators reuse channel patterns. These tests measure behavior under controlled assumptions and cannot predict human accuracy.

## Develop and contribute

- Run `./scripts/test.sh` for C++ and Python checks. See [automation](development/automation.md) for browser, macOS and firmware prerequisites.
- Read the [current status](development/status.md) and [hardware checklist](development/device-checks.md) before testing a board. Keep input locked when a connection fails.
- For research contributions, record the signal source, session split, rejected inputs and wrong predictions. Keep recordings, personal models, device identities and keys local.

## License

Original project code is available under the [MIT License](LICENSE). See [third-party notices](THIRD_PARTY.md) for dependencies and references. MyoGlyph is an independent project.
