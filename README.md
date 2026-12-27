# MyoGlyph

**From muscle signals to digital text.**

An open-source, standalone EMG-to-HID bridge that transforms muscle signals into gestures, handwriting, and keyboard input using on-device AI.

[한국어 안내](README.ko.md) · [Choose language support](languages/README.md) · [Development](development/README.md) · [Research](research/README.md)

MyoGlyph targets the M5Stack StickS3 and Meta Neural Band. The goal is to use a phone or computer as a standard Bluetooth HID host, with recognition running on the bridge. **Pre-hardware prototype.** The firmware builds and the signal pipeline runs on simulated inputs. Live band authentication, real handwriting accuracy and wireless HID on the target still need hardware validation.

## Start without a device

From the project directory, with Python 3.12 and a C++17 compiler:

```sh
./scripts/strokes.sh
./scripts/english.sh --prepared
python3 tools/lab.py recognize --english --mock --writer demo \
  --model .build/fixture/model.g5e --labels 'test-2@3!'
```

Look for `test-2@3!` in the last preview. This opt-in exercise generates synthetic signals locally. It never sends keystrokes.

## Choose what to build

| Component | Purpose |
| --- | --- |
| [MyoGlyph Firmware](firmware/) | Base image with no handwriting model, Korean font, dictionary or language lesson. Optional Korean build available separately. |
| [MyoGlyph Studio](tools/trainer/) | Local training. The Mac interface currently covers Korean. English letters, digits and punctuation use the [command line](languages/README.md). |
| [MyoGlyph Manager](tools/manager/) | Device settings, USB model transfer and evaluation, with a virtual device for testing. |
| [Research simulator](simulator/) | Offline WebAssembly experiments with synthetic Korean and English inputs. |

The device interface uses English. The Mac apps, simulator controls and detailed lab notes are currently mostly in Korean. Input language, interface language and the host keyboard layout are separate choices.

## Project boundaries

[Development](development/README.md) describes what can be built, installed and tested. [Research](research/README.md) records hypotheses, methods, experiments and limitations. Synthetic test results do not measure human recognition accuracy.

Keep recordings, personal models, device identities and keys local. Do not change band ownership or erase pairings for a simulation. See the [device checklist](development/device-checks.md) before connecting hardware.

## License

Original project code is available under the [MIT License](LICENSE). See [third-party notices](THIRD_PARTY.md) for dependencies and references. MyoGlyph is an independent project.
