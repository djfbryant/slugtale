# M3: dictation bar and settings window (issue #174)

> The package has since moved from `blood/` to the repo root. Otherwise these notes are a historical record.

Written 2026-12-24, on blood 0.0.22. The daemon from [M2](m2-notes.md) now draws a floating
dictation bar and, on request, a settings window, themed from Omarchy. The socket commands
`start`, `stop`, `toggle` and `status` are unchanged.

## Run it

```sh
export PATH="$HOME/.blood/bin:$PATH"
cd slugtale
export BLOOD_CC="$PWD/tools/ui-cc"   # required; see "Quirks"
blood check && blood test
blood build slugtale.main -o ./slugtale
./slugtale daemon                    # --no-ui for the headless M2 daemon
./slugtale settings                  # open, or bring back, the settings window
./slugtale reload-theme              # optional; theme changes are picked up within 2 s
```

The build links `libopenblas.so` (through transcribe.cpp): install `openblas`.

`SLUGTALE_SOCKET=/path` moves the socket, for running a second daemon beside the installed one.
`contrib/slugtale.desktop` is the launcher (not installed; it expects `slugtale` on `PATH` and an
icon named `slugtale`). `contrib/hyprland.lua` now floats and centres the settings window.

## Hosting design

One process. The main thread owns the windows (`ui.app.Runner`); the engine and the socket loop
are tasks. They send `UiEvent`s over a channel and write one byte to a wake pipe that the runner
watches. A second pipe lets the socket task report failure, and signals are watched as a file
descriptor.

| File | Holds |
| --- | --- |
| `theme.blood` | Palette and `colors.toml` parser |
| `bar.blood` | Bar view-model, no drawing: phases, the liquid's spring, enter/exit, timing |
| `vial.blood` | The vial as a list of flat shapes (pure) |
| `views.blood` | UI model and painting of both windows |
| `window_shell.blood` | Window declarations, layer-shell placement, logo upload |
| `ui_loop.blood` | Event loop, and recovery when the bar or desktop goes away |
| `logo.blood` | Generated 96x96 RGBA of `assets/slugtale.svg`, base64 |

- **Bar:** `OverlayHud` layer-shell surface, 248x66 (the vial and its overshoot and drop), the
  vial's foot 48 px above the bottom, no keyboard focus, no pointer input, hidden when idle. See
  "Blood vial bar".
- **Settings:** normal 480x360 window, app id `slugtale`. A second `slugtale settings` closes and
  reopens it, which is how it gets focus again.
- **No UI:** with no display or GPU the daemon logs one line and runs headless. `settings` and
  `reload-theme` then answer `error: the daemon has no UI`.
- **Bar lost** (output removed): it is reopened after 1 s, then every 10 s and at the next
  recording. While it is lost and no settings window is open, `ui_loop.blood` must not call
  `Runner.next`: polling the dead surface never returns.

## Theme mapping

Source: `~/.local/state/omarchy/current/theme/colors.toml`. Each key falls back on its own to the
built-in dark "blood" palette.

| Palette | From `colors.toml` | Fallback |
| --- | --- | --- |
| background | `background` | `#0d0406` |
| surface | `lighter_background` | `#1a0a0e` |
| foreground | `foreground` | `#f3e6e8` |
| dim (secondary text) | `dark_foreground` | `#b49399` |
| muted | `muted` | `#87505a` |
| selection (glass tint) | `selection` | `#54202b` |
| accent | `accent` | `#d4142c` |
| accent_bright | accent blended 30% toward foreground | `#ff3b4e` |
| red, green | `red`, `green` | `#ff3b4e`, `#8fd694` |

## Blood vial bar

Spec: [bar-vial-v2.html](bar-vial-v2.html). Its numbers are ported as they are, in its 248x56
coordinates; `vial.blood` follows the order of its `draw()` and `bar.blood` its `advance()`.

| Mockup | Here |
| --- | --- |
| `bg`, `fg` | theme `background`, `foreground` |
| `muted` (wall, neck ring), `tint` (glass) | theme `muted`, `selection` |
| `cap` | theme `accent` |
| blood, paper, shadow, white | fixed constants in `theme.blood` |
| `roundRect` | `View.paint_rect`; per-corner radii are built from several (`shape`) |
| filled and clipped paths (liquid, sweep) | 1 pt columns and rows cut to the bore in `vial.blood` |
| stroked paths | canvas lines |
| `bold monospace` | the file `fc-match monospace:bold` names, registered with the bar window |
| spring `speed` 19 / 16, damping 1.34, 4 substeps, `dt` capped at 50 ms | the same, on a 16 ms tick |
| CSS enter/exit transitions | the same Béziers in `BarModel.presence` |

**Transparency: the vial floats with no plate.** `ui` turns on a premultiplied-alpha swapchain for
Wayland panel surfaces (`ui_gpu_enable_transparency` in `linux/shell_linux.c`) and clears it to
nothing. Seen in a headless nested sway: a terminal window showed through all around the vial. It
has not been seen on the real Hyprland session. If a driver offered no premultiplied mode, `ui`
would fall back to an opaque dark 248x66 rectangle.

Headless renders are never transparent, so `render_tests.blood` puts the theme background behind
the vial, as the mockup's stage does. They are `m3/vial-<state>-<theme>.png`, at 2x.

Where it differs from the mockup:

- The GPU blends in linear light and a canvas in sRGB. Translucent marks have their opacity
  converted against the colour under them (`seen_alpha`), and the liquid's layers are pre-mixed.
- Bubbles need a voice (level above 0.08, held 150 ms). The mockup draws them all through
  recording.
- The label is the font's own boldest face, a touch lighter than Chromium's synthetic bold.
- The fade multiplies each shape's opacity, so lower layers show faintly through during the 150 ms.
- A level arrives every 30 ms from the engine; the mockup makes its own up.

Timing follows the mockup: Typed, No speech and Failed stay 1 s (was 0.6 s, and 1.6 s for a
failure), then leave over 150 ms. The label no longer gives the skip or failure reason; failures
still reach the desktop notification.

## Quirks found in Blood 0.0.22 and `ui`

- Packages fetched into `.blood/pkgs` are compiled with `-fno-gnu-inline-asm`, which `ui`'s Linux C
  shim cannot build under. `tools/ui-cc` drops the flag. A `.Path` dependency on `~/src/blood/pkg/ui`
  does not work either (callbacks are approved only for external packages, and it is outside the
  workspace). `tools/wgpu-cc` from M0 is no longer needed.
- `Runner` cannot pass layer-shell options, so `native/shim.c` stages them (`slug_anchor_bar`).
- With no window open, `Runner` watches no file descriptors and its timers stand still.
- The Linux host never reports reduced motion, so it is not honoured.
- The `ui` fonts have no `✓` glyph; the ticks are drawn.
- The `ui` canvas has strokes and unsmoothed triangles only; filled rounded rects are
  `View.paint_rect`, drawn under the group's canvas, so layers are stacked groups.
- The test runner drops `LD_LIBRARY_PATH` and times a test out after 30 s.
- The render tests pass without drawing anything on a machine with no GPU.

## Checked, and not

**Fixed (2026-12-24): `slugtale settings` answered `ok settings` but opened no window.** The cause
was in `ui_loop.blood`, not in opening the window. The request arrives as a routed fd event, and
`Runner.next` returns after handling it without running the shell again. `run_ui` then saw
`settings_open` with no open window, took that for a failed open and cleared the flag, so `ui` was
never asked (hence nothing logged: `is_open` false, `has_open_error` false). The bar's check had the
same mistake: a lost bar could not be reopened while the settings window was up.

A wanted window that is not open now counts as failed only if `Runner.has_open_error` says so;
otherwise `wake_now` makes the next turn open it at once. `run_ui` needs a real display, so no unit
test covers this; check it by opening the settings window.

For upstream (anomalyco/blood, `pkg/ui/app/runner.blood`): the doc comment on `Runner.next` ends its
turn with "post-route shell", but its `.Done` arm does `if r.is_post_route() { break }` before
`take_shell_dirty`, so a model change made by `update` there is not declared until the next call.

On the real Hyprland session the fixed build opened the window ([m3/settings-live.png](m3/settings-live.png)),
took a second `settings`, closed, reopened, showed the bar on a dry-run recording and shut down
cleanly. `ui` has no call to focus or raise a window on Wayland, so a second `settings` still closes
and reopens it. It was tiled there: the float rule in `contrib/hyprland.lua` was not in effect.

Renders of both windows in two palettes are in [m3/](m3/) and are rewritten by `blood test`. The
Wayland path was exercised in a headless nested sway: placement, show and hide, theme switch,
settings open/reopen/close, Copy by keyboard, no display, compositor killed, output removed.

Still to check on the real Hyprland session: the bar over a fullscreen game, that it does not take
focus from the typed-into window, mouse clicks on Copy, the settings float rule, and monitor
power off and on.

## Tray

Added 2026-12-24. The daemon shows a StatusNotifierItem with a `com.canonical.dbusmenu` menu, which
Omarchy's tray widget reads. `--no-tray` turns it off.

| File | Holds |
| --- | --- |
| `tray.blood` | Pure: icon, status, tooltip, menu, and what a click does |
| `tray_host.blood` | Talks to `native/tray.c`, registers, turns clicks into requests |
| `native/tray.c` | libdbus: bus name, properties, signals, menu layout, and a `poll` over raw fds |

| State | Icon | Dictate entry |
| --- | --- | --- |
| idle | `slugtale` | Start dictation |
| recording | `slugtale-recording` | Stop dictation |
| transcribing | `slugtale-transcribing` | Start dictation, disabled |

- Status is `NeedsAttention` for 4 s after a failure, or until the next recording.
- Left click opens the settings window. Quit shuts down as SIGTERM does; `Restart=on-failure`
  does not restart it. In `--no-ui` the tray still works, with Settings disabled.
- The main thread owns the bus. Commands go to the socket task over a channel and a wake pipe,
  because only that task may read the engine's replies.
- No watcher: one log line, and it registers when one appears or restarts. No bus, or a lost bus:
  one log line, and dictation carries on.
- **Omarchy shows only the tooltip's title** (`tooltipTitle`), so "Slugtale" on hover. The state and
  last transcript are published but not drawn there.
- The last transcript is readable by any program on your session bus.
- The icons are looked up in `~/.local/share/icons` (the three `assets/slugtale*.svg`).
- `std.sys.Poll` only takes descriptors it owns, hence `slug_poll`. `include_dirs` must stay inside
  the package; system headers are named with `-I` in `c_flags`.

Test on a private bus, never the desktop's: `dbus-run-session -- tools/tray-test.sh` (add `--ui`
for the nested-sway run). It passed both ways. Not seen on the real Omarchy bar.

