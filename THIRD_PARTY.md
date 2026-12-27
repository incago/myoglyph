# Third-party software and research references

The project license applies to original MyoGlyph code. SDKs, Python packages and training materials retain their own terms. The source checkout excludes downloaded toolchains, personal data and trained models.

| Component | Use and terms |
| --- | --- |
| [ESP-IDF v5.5.4](https://github.com/espressif/esp-idf/blob/v5.5.4/LICENSE) | Build dependency. Apache-2.0 with separately licensed components and binaries. |
| [M5Unified](https://github.com/m5stack/M5Unified/blob/9aac9ffe76ad186583d9a155dc45bb98e551976c/LICENSE) and [M5GFX](https://github.com/m5stack/M5GFX/blob/7b6f7d104c910a924e679af249334c17f8d132c3/LICENSE) | MIT, copyright M5Stack. See [graphics dependencies](https://github.com/m5stack/M5GFX#license) for individual fonts and libraries. |
| [efont](https://github.com/m5stack/M5GFX/blob/7b6f7d104c910a924e679af249334c17f8d132c3/src/lgfx/Fonts/efont/COPYRIGHT.txt) | Optional Korean and diagnostic images. BSD 3-Clause, The Electronic Font Open Laboratory. |
| [PyTorch](https://github.com/pytorch/pytorch/blob/v2.10.0/LICENSE), [NumPy](https://github.com/numpy/numpy/blob/v2.4.2/LICENSE.txt) and [meta-neural-py](https://pypi.org/project/meta-neural-py/0.1.0a1/) | Separate local training and optional sensor dependencies. |
| [Generic Neuromotor Interface](https://github.com/facebookresearch/generic-neuromotor-interface/blob/4fdef8fa6b9f95528ff600c4c55943ae481fa2a4/LICENSE) | Research reference only. No upstream code, datasets or weights included. |

The optional [gesture benchmark](research/uci-gestures.md) uses Krilova et al. (2018), [EMG Data for Gestures](https://doi.org/10.24432/C5ZP5C), UCI, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). It computes features and aggregate comparisons locally. The dataset is not bundled.

See [design references](development/design.md) for the versions and other works consulted. Before distributing compiled firmware, review the linked SDK components and include all applicable license texts, attribution and notices for the specific build.
