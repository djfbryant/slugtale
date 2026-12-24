# M0: toolchain setup and go/no-go (issue #171)

> The package has since moved from `blood/` to the repo root. Otherwise these notes are a historical record.

Run on 2026-12-24. Omarchy (Arch), Hyprland, i7-9750H, 16 GB, RTX 2070 Max-Q.

## Status

| Check | Result |
| --- | --- |
| Blood toolchain | pass |
| wgpu-native v29 | pass |
| Blood native UI window | pass |
| transcribe.cpp CPU build and run | pass |
| transcribe.cpp Vulkan build | **blocked**: `vulkan-headers` and `spirv-headers` not installed |
| Parakeet model | pass |
| Benchmark | CPU only |

**Go/no-go is not settled for Vulkan.** To unblock: `sudo pacman -S vulkan-headers spirv-headers`
(`shaderc`/`glslc` and `vulkan-icd-loader` are already installed).

## Versions

| Component | Version |
| --- | --- |
| Blood toolchain | `blood 0.0.22 (#22a8a91f, store vintage #97d9c993)` |
| anomalyco/blood (branch `dev`, shallow, `~/src/blood`) | `5d16fcec01f0ee129c39e84ac3cc46b77372969d` |
| wgpu-native | v29.0.1.1, zip sha256 `95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a` (matches GitHub's digest) |
| anomalyco/transcribe.cpp (`~/src/transcribe.cpp`) | 0.4.1, `5700f127e38dd53c4735ea23ef743b4b538eacd4` |
| clang / cmake / gcc | 23 / 4.4.4 / 16.2.1 |

## Environment

```sh
export PATH="$HOME/.blood/bin:$PATH"
export BLOOD_CC=/home/dbryant/just-vibes/slugtale/tools/wgpu-cc
# Only for shells started outside the desktop session (such as agent shells):
export XDG_RUNTIME_DIR=/run/user/1000 WAYLAND_DISPLAY=wayland-1
export HYPRLAND_INSTANCE_SIGNATURE=$(ls /run/user/1000/hypr | head -1)   # for hyprctl
```

## Commands

Blood (installer downloaded to `~/src/blood-install-dl`, read, then run):

```sh
curl -fsSL -o install.sh https://raw.githubusercontent.com/anomalyco/blood/dev/tools/install/install.sh
sh install.sh                          # installs to ~/.blood
blood new hello && cd hello && blood test && blood run    # in a temp dir
```

wgpu-native:

```sh
cd ~/src/wgpu-native-dl
curl -fsSLO https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-x86_64-release.zip
unzip -o wgpu-linux-x86_64-release.zip -d ~/.local/wgpu-native   # include/webgpu/, lib/
```

UI check:

```sh
git clone --depth 1 --branch dev https://github.com/anomalyco/blood ~/src/blood && cd ~/src/blood
blood build ui.checklist.main -o "$OUT/checklist"
"$OUT/checklist"                                                  # opens a window
"$OUT/checklist" --headless-render "$OUT/checklist.png" --frames 2
```

The checklist window showed up in `hyprctl clients -j` as a native Wayland client
(`xwayland: false`), and `grim` captured it with correct text and controls. The headless
render also worked. The binary links `~/.local/wgpu-native/lib/libwgpu_native.so` through
the wrapper's rpath.

transcribe.cpp:

```sh
cd ~/src/transcribe.cpp
cmake -S . -B build-cpu -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-cpu -j10
# Vulkan: configure fails today with "Could NOT find Vulkan (missing: Vulkan_INCLUDE_DIR)"
cmake -S . -B build-vulkan -G Ninja -DCMAKE_BUILD_TYPE=Release -DTRANSCRIBE_VULKAN=ON
cmake --build build-vulkan -j10
```

## Model

- URL: <https://huggingface.co/handy-computer/parakeet-tdt-0.6b-v2-gguf/resolve/main/parakeet-tdt-0.6b-v2-Q8_0.gguf> (repo commit `58239cf6d0ecb0af921e7936c1e5e0a8dba91dbb`)
- Path: `~/.local/share/slugtale/models/parakeet-tdt-0.6b-v2-Q8_0.gguf`
- Size: 729,574,912 bytes
- sha256: `f0d0e99cebb6d3b83f1f7069b82b5d3c2e39a54545b0da039cb4bafd9c4e5caa` (matches Hugging Face's ETag)
- License: CC-BY-4.0
- Why Q8_0: its published WER (1.69%) is within 0.01 point of F32, it is small enough for the
  8 GB GPU, and it is the quant the model's quick start uses. Smaller quants save at most
  255 MB and lose a little accuracy.

## Benchmark

`samples/jfk.wav` (11.0 s). Each figure is the median of 3 processes run with `-r 2`; the
CLI reports the timings of the last (warm) run. Inference = mel + encode + decode.

```sh
build-cpu/bin/transcribe-cli --backend cpu --threads 6 -m "$MODEL" -r 2 --timestamps none samples/jfk.wav
```

| Backend | Model load | Warm inference | Speed |
| --- | --- | --- | --- |
| CPU, 6 threads | 340 ms | 748 ms (734, 748, 748) | 15x realtime |
| CPU, 12 threads | 342 ms | 776 ms (747, 785, 776) | 14x realtime |
| Vulkan | not measured | not measured | blocked |

Load times are with the model file already in the page cache.

Transcript (correct): "And so, my fellow Americans, ask not what your country can do for
you, ask what you can do for your country."

## C API for M1

Header: `include/transcribe.h` (single public header, C ABI). Smallest example:
`examples/hello/main.c`.

```c
transcribe_status transcribe_open(const char *path,
    const struct transcribe_model_load_params *load_params,   /* NULL = defaults */
    const struct transcribe_session_params *session_params,   /* NULL = defaults */
    struct transcribe_session **out_session);
transcribe_status transcribe_run(struct transcribe_session *session,
    const float *pcm, int n_samples,                          /* 16 kHz mono f32, [-1,1] */
    const struct transcribe_run_params *params);              /* NULL = defaults */
const char *transcribe_full_text(const struct transcribe_session *session);
void transcribe_session_free(struct transcribe_session *session);
const char *transcribe_status_string(int status);             /* TRANSCRIBE_OK = 0 */
```

- To share or preload a model: `transcribe_model_load_file` + `transcribe_session_init`,
  then `transcribe_session_free` and `transcribe_model_free`.
- To choose a backend, fill `transcribe_model_load_params` with
  `transcribe_model_load_params_init` first (CPU = 1, VULKAN = 3, AUTO = 0). A zeroed struct
  is rejected.
- The returned text belongs to the session and is valid until the next run or free.
- A session is single-threaded. The library does not resample.
- If a run returns `TRANSCRIBE_ERR_BACKEND` (8), free, reload on CPU and retry.
- `transcribe_log_set` controls the library's stderr logging.
- Blood side (see `docs/guide/ffi.md` in Blood; not yet tried): a `[T]` parameter is passed as
  `(ptr, size_t)`, but `transcribe_run` takes `int n_samples`, so use `@ptr [f32]` plus an
  explicit `i32`, or a small C shim.

### Static linking

Static is the default (`TRANSCRIBE_BUILD_SHARED=OFF`). `cmake --install build-cpu --prefix DIR`
gives `DIR/include`, `DIR/lib/*.a` and `DIR/lib/transcribe-link.json`, which lists the link
line. `examples/hello/main.c` linked and ran this way with clang:

```sh
-Wl,--start-group -ltranscribe -lggml -lggml-cpu -lggml-base -Wl,--end-group \
  -lopenblas -lstdc++ -lm -lpthread -ldl
```

OpenBLAS stays a shared system dependency (`/usr/lib/libopenblas.so`). A Vulkan build will add
a ggml Vulkan library and the Vulkan loader; take the list from its own `transcribe-link.json`.
The CPU build uses `-march=native`, so it is not portable to other machines as built.

## Problems and risks

- Vulkan is blocked on the two packages above.
- `ui.smoke.main` builds but exits 3 here. It requires a font family named exactly "Segoe UI",
  "Avenir Next" or "DejaVu Sans", and none is installed (`ttf-dejavu` would satisfy it). Its
  headless PNG is blank for the same reason. The checklist example is not affected.
- Blood is pre-alpha with no backward compatibility before 1.0. Pin the toolchain version.
- `.Blood` package dependencies fetch the toolchain's release tag (`v0.0.22`), not the `dev`
  commit used for the UI check above.
- Limits of `pkg/ui` on Linux, from its README, that may affect Slugtale: no screen reader
  support, no input method under Wayland, `ui.desktop` (dialogs, notifications, clipboard
  files) returns `Unsupported`, and only the left mouse button reaches the app.

## M1: transcribe a WAV from Blood (issue #172)

The package is at the repo root. It runs on the CPU build of transcribe.cpp; Vulkan is still blocked.

```sh
export PATH="$HOME/.blood/bin:$PATH"          # BLOOD_CC is not needed for this package
cd slugtale
native/setup.sh                               # once, and after rebuilding transcribe.cpp
blood check && blood test                     # tests never load the real model
blood build slugtale.main -o ./slugtale
./slugtale transcribe ~/src/transcribe.cpp/samples/jfk.wav [--model PATH]
blood run -- transcribe ~/src/transcribe.cpp/samples/jfk.wav
```

The transcript goes to stdout; load and transcribe times go to stderr. On `jfk.wav`: load about
300 ms, transcribe about 840 ms, whole process about 2.7 s. The rest is mostly the model's
SHA-256 check, so M2's daemon should check once at startup.

| File | Holds |
| --- | --- |
| `transcriber.blood` | `service Transcriber`, `layer Parakeet` (loads once per `provide`), `layer FakeTranscriber`, the C imports |
| `wav.blood` | WAV to 16 kHz mono f32, using `audio` from Blood's packages |
| `model.blood` | Default model path; existence, size and SHA-256 check |
| `cli.blood`, `main.blood` | `@derive(cli.Command)` CLI; `main.blood` wires in the native engine |
| `native/shim.c`, `native/setup.sh` | C shim owning the session; transcribe.cpp install and link script |

**Vulkan switch point:** `native/setup.sh vulkan` (needs `build-vulkan` first). It installs that
build into `native/transcribe/` (gitignored) and generates the `libslugtranscribe.a` linker script
from its `transcribe-link.json`. `package.blood` does not change. Only the CPU path has been run.
The shim passes NULL load params, so the library picks the backend itself. The
`TRANSCRIBE_ERR_BACKEND` reload-on-CPU retry is not written yet.

Notes for M2:

- A `layer` that does `defer Native.close(handle)` (an `extern service` op directly) is refused
  with `unsupported construct: layer_step`. Wrap the op in a
  function (`close_session`).
- A session from `transcribe_open` is freed with `transcribe_close`, which also frees the model.
  `transcribe_session_free` alone would leak it.
- `Transcriber` is not a `shareable service`. Running it on a worker task will need that.
- `native/transcribe/` must exist before building. A fresh clone runs `native/setup.sh` first.
- The `audio` dependency is fetched from GitHub at the `v0.0.22` tag on first build, then cached.
- `blood lint` also reports on the `audio` package; only the lines outside `.blood/pkgs` and
  `audio.*` are ours.
- What M2 needs is present in `std` (read in source, not yet run): `std.sys.spawn_stdout_raw` with
  `ReadPipeChild.read_some`/`read_within`/`close`/`abort` (`std/sys/process/capture/read_pipe.blood`),
  `std.sys.Unix` (`std/sys/unix.blood`), `std.sys.Signals` (`std/sys/signals.blood`; Int, Term,
  Hup, Quit, Usr1, Usr2), and `std.tasks` with `PoolTasks` and `std.sync.Channel`
  (`std/tasks.blood`, `blood guide concurrency`).
