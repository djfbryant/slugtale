# Agent instructions

## Issue tracking

Use [GitHub Issues](https://github.com/djfbryant/slugtale/issues) for all project task tracking. Read the relevant issue before starting. Create issues for remaining work, update progress in the issue, and close it only when its acceptance checks pass.

```sh
gh issue list --repo djfbryant/slugtale
gh issue view "$SLUGTALE_ISSUE_NUMBER" --repo djfbryant/slugtale
gh issue create --repo djfbryant/slugtale --title "Task title" --body-file /tmp/slugtale-issue.md
gh issue close "$SLUGTALE_ISSUE_NUMBER" --repo djfbryant/slugtale --reason completed
```

Set `SLUGTALE_ISSUE_NUMBER` to the actual issue number returned by GitHub. Preserve dependencies and parent/child links in issue bodies. Use `priority:P0` through `priority:P4` and the existing type/status labels when needed. Keep durable technical facts in project documentation linked from the issue.

Do not commit or push unless the user asks. When handing off, report changed files, checks, issue status, and any unfinished work.

## Build and test

[README.md](README.md) lists the requirements and first-time setup. `native/transcribe/` is not in git, so run `native/setup.sh vulkan` once before the first check, and again after rebuilding transcribe.cpp.

```sh
export PATH="$HOME/.blood/bin:$PATH"
export BLOOD_CC="$PWD/tools/ui-cc"   # required for check, test and build
native/setup.sh vulkan
blood check
blood test                           # no model, microphone or desktop needed
blood build slugtale.main -o ./slugtale
```

`tools/ui-cc` drops one Clang flag so that Blood's `pkg/ui` compiles. The Blood toolchain is pinned at 0.0.22 and fetched packages are pinned in `package.lock`. Each test times out after 30 s.

## Layout

One Blood package at the repo root.

| Path | Holds |
| --- | --- |
| `package.blood` | Dependencies and the native link |
| `*.blood` | The app: engine, runtime, services, daemon, CLI, UI |
| `tests/` | Blood tests |
| `native/` | The only C (`shim.c`) and the transcribe.cpp install script |
| `tools/ui-cc` | The `BLOOD_CC` wrapper |
| `assets/`, `contrib/` | Logo; systemd unit, Hyprland snippets, desktop entry, Omarchy backend scripts |
| `docs/` | ADRs, research, and rewrite notes in `docs/blood-rewrite/` |

## Conventions

- Use the vocabulary in [CONTEXT.md](CONTEXT.md) in code and test names.
- `native/` holds mechanical shims only. Rules and decisions stay in Blood.
- Put side effects behind a `service` with a `layer`, and give tests a fake (see `services.blood`, `transcriber.blood`). Tests never load the real model.
- Keep `engine.blood` pure: inputs in, effects out.
- Render tests draw headlessly and write PNGs to `docs/blood-rewrite/m3/`. `blood test` rewrites them.
- Audio and transcripts never leave the machine (ADR-0001). Do not add a network path for them.

## Verification

The user runs Slugtale on this desktop. While verifying:

- Never open windows on the user's display, and never restart or stop their `slugtale.service`.
- Check the UI in a headless nested compositor, as [m3-notes.md](docs/blood-rewrite/m3-notes.md) describes.
- Run your own daemon on its own socket: set `SLUGTALE_SOCKET` for both the daemon and its clients.
- Use `--dry-run` so nothing is typed, copied or notified, and `--audio-file WAV` in place of the microphone.

State what you checked headlessly and what still needs a check on the real session.

## Non-interactive shell commands

`cp`, `mv` and `rm` may be aliased to prompt, which hangs an agent. Use `cp -f`, `mv -f`, `rm -f` (`-rf` for directories). Use `-o BatchMode=yes` with `ssh` and `scp`.
