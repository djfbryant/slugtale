# M5: settings, models, dictation modes (issue #176)

Written 2026-12-24, on blood 0.0.22 and transcribe.cpp v0.4.1.

## What it adds

A settings file and an interactive settings window, a model catalog with downloads, the hold,
toggle and voice-activated dictation modes, readiness checks, microphone and bar placement
choices, launch at login, a vocabulary and transcript cleanup.

## Design

- The daemon's **control task** (`control.blood`) owns the settings. The command line sends
  protocol lines over the socket. The settings window runs in the daemon and sends the same lines
  over an in-process channel. Both are answered by `Controller.handle`.
- A change goes out as `Configure` to the engine, `Load` to the transcriber when the model
  changed, and a snapshot to the windows.
- `engine.blood` stays pure. In voice mode it sends audio to a detector task, gets frame scores
  back, and `voice.blood` turns them into utterances. 3 frames of 32 ms at 0.5 or more start one;
  800 ms below 0.35 ends it; 320 ms of audio before the start is kept; fewer than 8 voiced frames
  is dropped.
- The speech detector is Silero VAD through transcribe.cpp when it is downloaded, else the voice
  level.
- Desktop access sits behind services with fakes (`platform.blood`, `downloads.blood`,
  `speech.blood`). `LinuxPlatform` is real. The macOS and Windows layers are stubs.
- Downloads go to `<file>.part` with `curl` (HTTPS only), are checked for size and SHA-256, then
  renamed. One at a time, no resume.

New protocol lines: `key down`, `key up`, `set KEY VALUE`, `get [KEY]`, `vocab add|remove|list`,
`models`, `download ID`, `cancel-download`, `delete ID`, `check`. A reply may now span lines.

## Model catalog

From [anomalyco/hex](https://github.com/anomalyco/hex) (`src/transcription/artifacts.rs` and
`definitions.rs`), limited to architectures that transcribe.cpp v0.4.1 registers. Speed and word
error figures are Hex's, not measured here.

`parakeet-v2` (default), `parakeet-unified-en`, `parakeet-v3`, `parakeet-ultra`, `orukeet`,
`bark-3-pro`, `bark-3-clean`, `nemotron-3.5`, `whisper-turbo`, `qwen3-asr-0.6b`,
`qwen3-asr-1.7b`, `cohere-transcribe`, `granite-speech-5`, `gigaam-v3`, `qwencleo-asr`,
`ivrit-whisper`, `nb-whisper`, `kb-whisper`, and the `silero-vad` speech detector.

`nb-whisper` and `kb-whisper` are whisper.cpp `.bin` files.

**Only Parakeet v2 and Silero VAD have been loaded and run.** The rest were chosen by reading the
source.

Left out:

| Hex model | Why |
| --- | --- |
| Fluid Speech Pro | Needs Hex's patch for a pre-Conformer encoder block |
| Cohere Transcribe 2, 2 Nano | Architecture `cohere_v2` is not in v0.4.1 |
| Apple Speech | A macOS system model |

## Vocabulary

v0.4.1 accepts vocabulary hints for Whisper, Qwen3-ASR, Granite 4.x, Fun-ASR-Nano and MOSS, and
not for Parakeet. The terms are passed to models that report the feature. For every model,
`apply_vocabulary` also rewrites case and spelling ("hyper land" is not matched; "hypr land" is
rewritten to "Hyprland"). With Parakeet this post-pass is the only effect.

## Checks

`blood check` passes. `blood test`: 111 passed, 0 failed. `dbus-run-session -- tools/tray-test.sh`
passed headlessly.

Headless daemon with `--dry-run --audio-file` (jfk.wav padded with silence): hold, toggle and
voice modes delivered text; voice mode split it into three utterances with both detectors. Silero
downloaded from Hugging Face and matched its SHA-256. With a fake `curl`: a corrupted file was
rejected and removed, a failure was reported, and a download was cancelled. A broken model file
blocked dictation with a message, and switching back to Parakeet v2 reloaded it.

Nested headless sway, with a virtual pointer and `wtype`: mode buttons, the cleanup toggle, tabs,
adding a term by Enter and by Add, Remove, a Silero download, bar position and launch at login
(dry run) all worked. The listening vial showed. Rendered screens are in [m5/](m5/).

## Not checked

On the real session: the microphone, `pw-record --target`, the source list, typing and the
clipboard, `systemctl --user enable`, the Hyprland binds and window rule, bar position, and
monitor choice on more than one monitor.

## Limits

- Monitor choice assumes `pkg/ui` numbers outputs in Wayland registry order.
- Hand edits to `settings.toml` are read when the daemon starts.
- `slugtale transcribe` uses the default model, or `--model`, not the selected one.
- Voice mode listens only after a key press, not from daemon start.
- Readiness is checked at start, on a settings change, on `check` and when dictation is blocked.
