# Security Policy

## Supported Versions

The Blood rewrite of Slugtale has no tagged releases yet. Security fixes target
the latest source. Releases of the earlier Rust/Tauri app are a different
codebase.

## Reporting a Vulnerability

Please do not open a public issue for an active vulnerability.

Use GitHub's private vulnerability reporting for this repository when available.
If private reporting is not enabled, contact the repository owner privately and
include:

- A clear description of the issue.
- Steps to reproduce it.
- The affected operating system and Slugtale commit or version.
- Any proof-of-concept code, logs, or screenshots needed to verify the report.

We will acknowledge valid reports as soon as practical, investigate the impact,
and publish a fix or mitigation before public disclosure when the issue affects
users.

## Current Data Handling

Slugtale is a local-only dictation app for Linux.

### Network

Slugtale opens no network connections when it runs. It has no telemetry, no
update check and no remote transcription. Its sockets are Unix sockets.

Setup does use the network: you install the toolchain and libraries, the first
build fetches Blood packages from GitHub (pinned in `package.lock`), and you
download the speech model by hand. The daemon loads the model only if its size
and SHA-256 match.

### Audio and transcripts

- Audio is captured with `pw-record` only while recording, held in memory, and
  processed locally. Slugtale does not write it to disk.
- The transcript is typed with `wtype` and copied with `wl-copy`. It is passed
  on standard input, not on the command line.
- **The transcript stays on the clipboard.** A clipboard manager or clipboard
  history can keep it.
- **The daemon writes each transcript to standard error.** Under the systemd
  user unit, that puts transcript text in your user journal.
- The settings window shows the last transcript, held in memory only.
- Slugtale keeps no dictation history of its own.

### The control socket

The daemon listens on `$XDG_RUNTIME_DIR/slugtale.sock` with mode `0600`, or on
`$SLUGTALE_SOCKET` if set. Any process running as your user can connect and
start or stop recording. Keep a custom socket path in a private directory.

If future work changes these data-handling guarantees, the security policy and
user-facing documentation should be updated in the same change.
