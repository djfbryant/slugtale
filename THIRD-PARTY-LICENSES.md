# Third-Party Licenses

Slugtale is MIT-licensed (see [LICENSE](LICENSE)). This file records the software
and model it uses. Checked 2026-12-24.

## Compiled into the binary

| Component | License | Source of the license |
| --- | --- | --- |
| Blood standard library (toolchain 0.0.22) | MIT, Copyright (c) 2026 Anomaly | `LICENSE` in [anomalyco/blood](https://github.com/anomalyco/blood) |
| Blood packages `abi`, `audio`, `ui`, `ui.app`, `ui.authority`, `ui.doc`, `ui.handoff`, `ui.render_plan`, `ui.tokens` (pinned in `package.lock`) | MIT | Same file |
| Wayland protocol code generated into `ui` (`linux/third_party/`) | MIT-style permission notice | Headers of the generated files |
| [transcribe.cpp](https://github.com/anomalyco/transcribe.cpp) 0.4.1 | MIT, Copyright (c) 2026 The transcribe.cpp authors | Its `LICENSE` |
| ggml (vendored in transcribe.cpp) | MIT, Copyright (c) 2023-2026 The ggml authors | `ggml/LICENSE` |
| Silero VAD and miniz (vendored in transcribe.cpp) | MIT | transcribe.cpp `THIRD-PARTY-LICENSES.md` |

## Shared libraries

| Component | License | Source of the license |
| --- | --- | --- |
| [wgpu-native](https://github.com/gfx-rs/wgpu-native) v29.0.1.1 | MIT or Apache-2.0 | `LICENSE.MIT` and `LICENSE.APACHE` at that tag (the release zip has no license file) |
| `webgpu.h` (headers, from the same zip) | BSD-3-Clause | SPDX line in the header |

These come from your distribution and are not distributed by Slugtale. The
licenses are those in the Arch package metadata.

| Library | License |
| --- | --- |
| wayland, libxkbcommon, harfbuzz | MIT |
| libxcb | X11 |
| freetype2 | FTL or GPL-2.0-or-later |
| fontconfig | HPND and Unicode-DFS-2016 |
| openblas | BSD-3-Clause |
| vulkan-icd-loader | Apache-2.0 |
| libdbus | AFL-2.1 or GPL-2.0-or-later |
| libstdc++, libgcc | GPL-3.0-or-later with GCC runtime exception |

`pw-record`, `stdbuf`, `wtype`, `wl-copy`, `notify-send` and `fc-match` are run
as separate programs and are not part of Slugtale.

## Speech model

[NVIDIA Parakeet TDT 0.6B v2](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v2),
CC-BY-4.0, by NVIDIA. Slugtale uses the Q8_0 GGUF conversion published by
[handy-computer](https://huggingface.co/handy-computer/parakeet-tdt-0.6b-v2-gguf),
also marked CC-BY-4.0. Both licenses are from the Hugging Face model cards.

The model is downloaded by the user and is not distributed with Slugtale. Anyone
who redistributes it must give the attribution CC-BY-4.0 requires.

## Distributing binaries

Include the MIT, BSD and other copyright notices above with any binary you
distribute. transcribe.cpp and the Blood packages are statically compiled in.
