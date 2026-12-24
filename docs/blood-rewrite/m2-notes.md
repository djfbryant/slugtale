# M2: headless dictation daemon (issue #173)

> The package has since moved from `blood/` to the repo root. Otherwise these notes are a historical record.

Written 2026-12-24, on blood 0.0.22. Hold a key, speak, release; the text is typed into the focused
window and left on the clipboard. CPU inference.

## Run it

```sh
export PATH="$HOME/.blood/bin:$PATH"
cd slugtale
native/setup.sh                               # once (see m0-notes.md)
blood check && blood test                     # no model, mic or desktop needed
blood build slugtale.main -o ./slugtale
./slugtale daemon                             # leave running; logs to stderr
```

| Daemon option | Effect |
| --- | --- |
| `--dry-run` | Log the text; run neither `wtype`, `wl-copy` nor `notify-send` |
| `--audio-file WAV` | Use the file as the microphone. The whole file arrives at once, not in real time |
| `--model PATH` | Another GGUF (it must still pass Parakeet's size and SHA-256 check) |

Needs `pw-record`, `stdbuf`, `wtype`, `wl-copy`, `notify-send`, `XDG_RUNTIME_DIR` and, to type,
`WAYLAND_DISPLAY`. The model is checked and loaded once, before the socket appears (about 3 s).

## Hyprland

Snippets: `contrib/hyprland.lua` (Omarchy's Lua config) and `contrib/hyprland.conf`.
Nothing under `~/.config/hypr` was edited.

```lua
local slugtale = os.getenv("HOME") .. "/just-vibes/slugtale/slugtale"
o.bind_hold("F9", "Slugtale: start dictation", slugtale .. " start", "Slugtale: stop dictation", slugtale .. " stop")
```

## Socket protocol

Unix stream socket `$XDG_RUNTIME_DIR/slugtale.sock`, mode 0600. One command per connection: the
client sends a line, reads a line, and both close. A client silent for 1 s is dropped.

| Request | Replies |
| --- | --- |
| `start` | `ok recording`, `ignored: already recording`, `ignored: busy transcribing` |
| `stop` | `ok transcribing`, `ignored: not recording` |
| `toggle` | as `start` when not recording, as `stop` when recording |
| `status` | `idle`, `recording`, `transcribing` |
| anything else | `error: unknown command` |

The client exits 1 for `error:` replies and when no daemon answers. `ignored` exits 0.
`stop` answers before the transcription is done, and answers `ok transcribing` even when the
recording is then skipped.

A recording is skipped when it is under 0.3 s or no 30 ms chunk has a voice level above 0.08. It
stops itself at 5 minutes. SIGINT or SIGTERM stops any recording and removes the socket; a
transcript still in progress is dropped.

## Layout

| File | Holds |
| --- | --- |
| `engine.blood` | The pure state machine: `Engine.handle(input, effects)`, `EngineEvent` |
| `runtime.blood` | `Channels`, `engine_loop`, `capture_loop`, `transcribe_loop` |
| `services.blood` | `Mic`, `Output`, `Notifier`, `Events` and their layers |
| `daemon.blood` | Socket server, signals, clients |
| `level.blood`, `protocol.blood` | Voice level; commands, states, replies |
| `main.blood` | Wires the real layers and forks the tasks |

The main thread runs the socket server. Three tasks under `std.tasks.PoolTasks` run the model
(the only user of the Transcriber session), the microphone and the engine. They talk only through
unbounded channels.

## Events for M3

Provide an `Events` layer in `engine_task` (main.blood). `publish` is called on the engine task, in
order:

| `EngineEvent` | When |
| --- | --- |
| `StateChanged { state }` | `Idle`, `Recording`, `Transcribing` |
| `Level { level }` | every 30 ms of audio, 0..1; also just after `Transcribing` for the tail |
| `Transcript { text }` | just before the text is delivered |
| `Skipped { reason }` | `too short`, `no speech`, `empty transcript`, `filler` |
| `Failed { message }` | capture, transcription or delivery failed |

A UI sends commands the way the socket server does: `inbox.send(.Command { command })`, then one
`replies.recv()`. The reply channel is shared, so only one task may send commands. A UI with its
own buttons needs either the socket, or a per-command reply channel added first.

### Running `ui` in the same process

- `ui.run` and `ui.app.run` expose no way to be woken by another task. `Cmds.send` only works from
  inside the UI's own `on`. Use `ui.app.Runner`: its `next(state, shell, draw, update)` loop has a
  `shell` callback where `sh.fd(fd, msg)` delivers `msg` when `fd` is readable.
- Plan: a `UiEvents` layer does `events.send(event)` and writes a byte to one end of
  `std.sys.Unix.pair_nonblocking()`. `shell` declares the other end; `update` drains the bytes and
  calls `events.try_recv()`. A spike of this shape (fork under `PoolTasks`, `Runner`, `Shell.fd`,
  `try_recv` in `update`) passed `blood check`. It was **not run**.
- The window goes on the main thread, so the socket server moves into a fork. Its signal watcher
  is linear and cannot be moved into a fork: open it inside that task (but still block the signals
  before the pool starts threads), or watch `Signals.poll_fd` with a second `Shell.fd`.
- Linux `Shell.fd` is implemented (`blood_ui_watch_fd` in `linux/shell_linux.c`).
- The bar should be `WindowKind.OverlayHud`: `pkg/ui` uses `wlr-layer-shell` for it, without
  keyboard focus, so `wtype` still reaches the app underneath (read in source, not run). Use
  `QuitPolicy.Explicit` if the window is hidden when idle.
- **Build problem to solve first.** The spike failed to link: `ui` as a `.Blood` dependency with
  `tools/wgpu-cc` is refused (`.../webgpu/webgpu.h is outside package root`), also with `-isystem`.
  M0 only built `ui` from inside the Blood checkout. Untried: install wgpu-native's headers and
  library under `/usr/local` (needs sudo), or make `ui` a workspace member with a `.Path` source.

## Blood quirks found

- `std.tasks.with_timeout` does not exist; the syntax is `with_timeout(d) { .. }`. It did not end a
  blocked `std.sys.Net.recv` on the main task, so the daemon waits with `std.sys.Poll` instead.
- Layer state cannot be mutated by ops, and linear layer state needs its own `defer`. The linear
  `ReadPipeChild` therefore lives inside `Mic.record`.
- A `fork` cannot take a non-copy local by move; pass it by view or send it through a channel.
  Fields of a linear struct could not be borrowed into a `fork`: destructure it first.
- An extern service used in a `fork` must be `shareable extern service`, and is provided at `main`.
  `std.tasks.PoolTasks` can only be provided at `main` or in a test.
- A match arm cannot be a bare `let`; wrap it in braces.
- `ReadPipeChild.abort` is SIGKILL.
- `pw-record ... -` writes a Sun `.au` header and big-endian samples unless given `--raw`, and
  buffers stdout in 4 KiB blocks (128 ms) unless run under `stdbuf -o0`.

## Limits and open points

- `start` and `stop` are two processes. A tap of a few milliseconds could deliver `stop` first,
  leaving a recording running until the next press or the 5 minute cap. Not observed.
- A quiet room can pass the voice threshold: one 2 s test transcribed "Ah." and would have typed
  it. Another transcribed nothing.
- Typing with modifiers still held could trigger app shortcuts. A single unmodified key avoids it.
- Ctrl+C in the daemon's terminal also reaches a running `pw-record`, which may log a capture error
  during shutdown.
- Not tested: live `wtype` typing into real windows, and the Hyprland bind itself. The
  `wl-copy`/`wtype`/`notify-send` path was run against stand-in scripts.

## Filler filter and GPU warm-up (added 2026-12-24)

- A transcript made only of hesitation sounds (mm, mmm, mhm, hm, hmm, ah, uh, um, eh, oh, er, erm,
  uh-huh; case and punctuation ignored) is skipped as `filler`. "Um, send the email." is delivered
  unchanged. The rule is `is_only_filler` in `engine.blood`. It covers the "Ah." case above, and
  also drops a deliberate one-word "Oh."
- transcribe.cpp is now the Vulkan build. The daemon transcribes 1 s of silence after loading and
  before listening, and logs `slugtale: warm-up N ms` (2363 ms in the `--audio-file` check). A
  failed warm-up is logged and the daemon carries on. It also runs in `--audio-file` mode.
