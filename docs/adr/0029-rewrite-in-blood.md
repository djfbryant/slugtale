# Rewrite Slugtale in Blood, Linux First

Slugtale is rewritten in anomalyco's [Blood](https://github.com/anomalyco/blood) language, replacing the Rust/Tauri app and its JavaScript settings UI. The first platform is Omarchy (Hyprland, Wayland). macOS comes later, also in Blood. The old app stays on the `main` branch and Linux work in progress is parked on `linux-wip-whisper-wayland`. ADR-0001 (local-only processing) is unchanged. Tracked in issue #170.

## Decision

- **Everything is Blood, including the UI.** The dictation bar and settings window use Blood's `pkg/ui`, themed from the active Omarchy theme. The only C is `native/shim.c`, which makes mechanical calls into C libraries. Rules stay in Blood.
- **One daemon.** `slugtale daemon` owns the model, microphone, engine and windows. Other `slugtale` commands talk to it over a Unix socket.
- **One model.** Parakeet TDT 0.6B v2 (Q8_0 GGUF), run by [transcribe.cpp](https://github.com/anomalyco/transcribe.cpp) on Vulkan, with CPU as the fallback. The user downloads it once; the daemon checks its size and SHA-256.
- **Omarchy owns the hotkey.** Slugtale is an Omarchy dictation backend (`contrib/omarchy/`), so Omarchy's dictation keys call `slugtale start`, `stop` and `toggle`. Slugtale registers no global shortcut and uses no desktop portal.
- **Existing Wayland tools.** `pw-record` captures audio, `wl-copy` puts the transcript on the clipboard and `wtype` types it.

## Cut

Windows, X11 and, for now, macOS. Whisper, Apple Speech, multiple engines and second opinion. Wake word and voice activation. Usage counts and typing baseline. Updater and release packaging. Permission and readiness flows. Transcript cleanup beyond trimming and skipping filler-only results. Dictation segments and pause flush. Audible cues and cancel controls. Pinning and checking the text target. The settings file and the transcription timing log. Launch-at-login prompts, replaced by a systemd user unit.

The tray icon was first on this list; it was later added back as a StatusNotifierItem over libdbus (`native/tray.c`, `tray.blood`).

## Consequences

- Blood is pre-alpha with no backward compatibility before 1.0. The toolchain is pinned at 0.0.22 and fetched packages are pinned in `package.lock`.
- Building needs `BLOOD_CC=$PWD/tools/ui-cc`, a Clang wrapper that drops `-fno-gnu-inline-asm` so that `pkg/ui`'s Linux C code compiles when fetched as a dependency.
- `pkg/ui` on Linux has no screen reader support and no input method under Wayland.
- Text is typed into whatever window has focus when transcription ends.
- Every transcript goes to the clipboard, so clipboard history can keep it.
- Deferred: macOS, an install script (issue #175), and a retry on CPU when the GPU fails mid-run.
