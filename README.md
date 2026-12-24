# Slugtale

Slugtale is local-only voice dictation. Hold a key, speak, release: the text is
typed into the window you are using. Speech recognition runs on your computer.

Slugtale is written in [Blood](https://github.com/anomalyco/blood), a pre-alpha
language. It runs on **Linux, on Omarchy (Hyprland, Wayland)**. macOS is planned.
The earlier Rust/Tauri app is on the `main` branch.

## What it does

- Records with PipeWire and transcribes through
  [transcribe.cpp](https://github.com/anomalyco/transcribe.cpp), on the GPU with
  Vulkan, or on the CPU. The default model is Parakeet TDT 0.6B v2 (English);
  others can be downloaded and switched to from the settings window.
- Dictates by hold-to-talk, press-to-toggle, or voice activation.
- Types the transcript into the focused window and leaves it on the clipboard.
- Removes "um" and "uh", tidies capitals and spacing, and spells your vocabulary
  terms the way you wrote them.
- Skips accidental taps, silence and recordings that are only "um" or "mm".
- Shows a floating blood vial while you dictate, which never takes focus, and has
  a settings window. Both follow your Omarchy theme.
- Puts an icon in the system tray that shows idle, listening, recording or transcribing,
  with a menu to start or stop dictation, open the settings, or quit.
- Works as an Omarchy dictation backend.

On an RTX 2070 Max-Q, an 11-second clip takes about 160-190 ms to transcribe
with Vulkan, and about 840 ms on the CPU.

## Requirements

- Blood toolchain 0.0.22, and Clang.
- A Vulkan driver.
- wgpu-native v29, installed in `/usr/local`.
- libdbus with its headers, for the tray icon.
- PipeWire (`pw-record`), `pactl` (from `libpulse`), `wtype`, `wl-clipboard`,
  `libnotify`, `curl` and coreutils.
- OpenBLAS, libdbus, and the Wayland, XCB, xkbcommon, FreeType, HarfBuzz and
  Fontconfig development files.
- To build transcribe.cpp: CMake, Ninja, jq, `shaderc`, `vulkan-headers` and
  `spirv-headers`.

On Arch, apart from Blood, wgpu-native and your GPU's Vulkan driver:

```sh
sudo pacman -S --needed clang cmake ninja jq shaderc vulkan-headers spirv-headers \
  vulkan-icd-loader openblas dbus wayland libxcb libxkbcommon freetype2 harfbuzz \
  fontconfig pipewire libpulse wtype wl-clipboard libnotify curl
```

Install Blood with its installer (read the script before you run it):

```sh
curl -fsSL -o install.sh https://raw.githubusercontent.com/anomalyco/blood/dev/tools/install/install.sh
sh install.sh                     # installs to ~/.blood
export PATH="$HOME/.blood/bin:$PATH"
```

Install wgpu-native, from the repository root or any scratch directory:

```sh
curl -fsSLO https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-x86_64-release.zip
unzip wgpu-linux-x86_64-release.zip -d wgpu-native
sudo cp -r wgpu-native/include/webgpu /usr/local/include/
sudo cp wgpu-native/lib/libwgpu_native.so wgpu-native/lib/libwgpu_native.a /usr/local/lib/
```

## Build

Build transcribe.cpp once. `native/setup.sh` looks for it in
`~/src/transcribe.cpp`; set `TRANSCRIBE_CPP` to use another directory.

```sh
git clone https://github.com/anomalyco/transcribe.cpp ~/src/transcribe.cpp
cd ~/src/transcribe.cpp
git checkout 5700f127e38dd53c4735ea23ef743b4b538eacd4
cmake -S . -B build-vulkan -G Ninja -DCMAKE_BUILD_TYPE=Release -DTRANSCRIBE_VULKAN=ON
cmake --build build-vulkan
```

Then, in the Slugtale repository:

```sh
native/setup.sh vulkan
BLOOD_CC=$PWD/tools/ui-cc blood build slugtale.main -o ./slugtale
```

The first build fetches Blood packages from GitHub.

## Test

```sh
BLOOD_CC=$PWD/tools/ui-cc blood test
```

The tests need no model, microphone or desktop. They rewrite the rendered images
in `docs/blood-rewrite/m5/`.

## Install

The binary:

```sh
install -Dm755 slugtale ~/.local/bin/slugtale
```

The service, icon and desktop entry:

```sh
install -Dm644 contrib/slugtale.service ~/.config/systemd/user/slugtale.service
install -Dm644 assets/slugtale.svg ~/.local/share/icons/hicolor/scalable/apps/slugtale.svg
install -Dm644 assets/slugtale-listening.svg ~/.local/share/icons/hicolor/scalable/apps/slugtale-listening.svg
install -Dm644 assets/slugtale-recording.svg ~/.local/share/icons/hicolor/scalable/apps/slugtale-recording.svg
install -Dm644 assets/slugtale-transcribing.svg ~/.local/share/icons/hicolor/scalable/apps/slugtale-transcribing.svg
install -Dm644 assets/slugtale-128.png ~/.local/share/icons/hicolor/128x128/apps/slugtale.png
install -Dm644 assets/slugtale-32.png ~/.local/share/icons/hicolor/32x32/apps/slugtale.png
install -Dm644 contrib/slugtale.desktop ~/.local/share/applications/slugtale.desktop
systemctl --user daemon-reload
```

The Omarchy dictation backend:

```sh
install -Dm755 contrib/omarchy/omarchy-dictation-slugtale ~/.local/bin/omarchy-dictation-slugtale
install -Dm755 contrib/omarchy/omarchy-install-dictation-slugtale ~/.local/bin/omarchy-install-dictation-slugtale
```

Add the entry in `contrib/omarchy/menu-entry.jsonc` inside the braces of
`~/.config/omarchy/extensions/omarchy-menu.jsonc`. Then choose **Slugtale** under
**Setup > Defaults > Dictation**. This enables and starts `slugtale.service`.

Without the Omarchy backend, start the service yourself with
`systemctl --user enable --now slugtale.service`, and bind keys as in
[contrib/hyprland.lua](contrib/hyprland.lua) or
[contrib/hyprland.conf](contrib/hyprland.conf) (both use F9).

## Models

With the daemon running, download the default model (about 730 MB) from the
settings window under **Models**, or:

```sh
slugtale download parakeet-v2
slugtale models               # the catalog, with what is downloaded and in use
slugtale set model parakeet-v3
```

Downloads come from Hugging Face at pinned revisions, and a file is kept only if
its size and SHA-256 match. They are stored in `~/.local/share/slugtale/models`
(or under `$XDG_DATA_HOME`). Only Parakeet v2 and the Silero VAD speech detector
have been run here; the other catalog entries are untried. See
[m5-notes.md](docs/blood-rewrite/m5-notes.md).

## Use

Slugtale follows Omarchy's dictation keys: <kbd>Ctrl</kbd> + <kbd>`</kbd> is the
dictation key and <kbd>Alt</kbd> + <kbd>`</kbd> always toggles. They are bound in
`~/.config/hypr/bindings.lua` like this:

```lua
o.bind_hold("CTRL + grave", "Start dictation (push-to-talk)", "omarchy-dictation start", "Stop dictation (push-to-talk)", "omarchy-dictation stop")
o.bind("ALT + GRAVE", "Toggle dictation", "omarchy-dictation toggle")
```

What the dictation key does is the **dictation mode**:

- **Hold to talk** (default): record while the key is held.
- **Press to toggle**: press to start, press again to stop.
- **Voice activated**: press to start listening. Each thing you say is typed
  after a pause; press again to stop. The microphone stays open while listening.
  Speech is found by loudness, or by Silero VAD once it is downloaded
  (`slugtale download silero-vad`).

To float the settings window, add the `o.window` line from
`contrib/hyprland.lua` (640×560).

| Command | Does |
| --- | --- |
| `slugtale start`, `stop`, `toggle` | Control recording |
| `slugtale key down`, `key up` | The dictation key, read according to the mode |
| `slugtale status` | Print `idle`, `listening`, `recording` or `transcribing` |
| `slugtale settings` | Open the settings window |
| `slugtale get [KEY]`, `set KEY VALUE` | Read or change settings |
| `slugtale vocab list`, `add TERM`, `remove TERM` | Edit the vocabulary |
| `slugtale models`, `download ID`, `cancel-download`, `delete ID` | Manage models |
| `slugtale check` | Check microphone, typing, clipboard, notifications and model |
| `slugtale reload-theme` | Read the Omarchy theme again |
| `slugtale daemon` | Run the daemon (`--no-ui`, `--no-tray`, `--dry-run`, `--model PATH`, `--audio-file WAV`) |
| `slugtale transcribe FILE` | Transcribe a WAV file (`--model PATH`) |

The settings are `model`, `language`, `mode` (`hold`, `toggle`, `voice`),
`microphone` (`auto` or a PipeWire source name), `prefer-builtin`,
`bar-position` (`bottom-left`, `bottom-center`, `bottom-right`), `monitor`,
`cleanup` and `launch-at-login`. The daemon keeps them in
`~/.config/slugtale/settings.toml` (or under `$XDG_CONFIG_HOME`), and reads that
file when it starts.

A recording stops by itself after five minutes. Logs:
`journalctl --user -u slugtale`.

## Privacy

Audio and transcripts never leave your computer. There is no cloud path and no
telemetry. The network is used only to download a model you ask for. Note that each transcript stays on the clipboard and is written to the
daemon's log (your user journal). See [SECURITY.md](SECURITY.md).

## Project

Work is tracked in [GitHub Issues](https://github.com/djfbryant/slugtale/issues),
under epic [#170](https://github.com/djfbryant/slugtale/issues/170). Decisions are
in [docs/adr/](docs/adr/), starting with
[ADR-0029](docs/adr/0029-rewrite-in-blood.md) for the rewrite.

## License

[MIT](LICENSE). See [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md).
