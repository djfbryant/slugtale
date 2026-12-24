# Slugtale

Slugtale is a local-only voice dictation app. It turns a user's speech into text and types that text into the window they are using.

## Language

**Dictation**:
One stretch of speech, from the start of recording to the text arriving.
_Avoid_: Speech job, voice note

**Recording**:
The state in which the microphone is open. A recording ends on stop, or by itself after five minutes.
_Avoid_: Capturing

**Listening**:
The state in voice-activated mode in which the microphone is open and no one is speaking yet. Speech starts a recording; a pause ends it.
_Avoid_: Recording, standby

**Dictation Mode**:
What the dictation key does: hold to talk, press to toggle, or voice activated.
_Avoid_: Hotkey mode, input mode

**Speech Detector**:
What finds the start and end of speech while listening: the Silero VAD model, or else the voice level.
_Avoid_: Wake word

**Transcribing**:
The state after recording, while the model turns the audio into text.
_Avoid_: Processing, decoding

**Transcript**:
The text the model produces for one dictation. It is always complete; there is no partial text.
_Avoid_: Output, result

**Cleanup**:
The fixed rules that remove hesitation sounds and tidy spacing, capitals and punctuation in a transcript. It never rewords.
_Avoid_: Polishing, post-processing, formatting

**Vocabulary**:
The user's terms, spelled as they want them. Transcripts are rewritten to match, and models that accept hints are told them.
_Avoid_: Dictionary, custom words

**Delivery**:
Putting the transcript in front of the user: copying it to the clipboard, then **typing** it into the focused window.
_Avoid_: Insertion, paste

**Voice Level**:
A loudness reading from 0 to 1 for each 30 ms of audio. Above 0.08 counts as speech.
_Avoid_: Volume, RMS (which is the raw input to it)

**Skip Reason**:
Why a recording delivered nothing: too short, no speech, empty transcript, or filler (only hesitation sounds).
_Avoid_: Error, rejection

**Engine Event**:
What the engine tells the rest of the app: state changed, level, transcript, skipped, or failed.
_Avoid_: Callback, message

**Daemon**:
The resident `slugtale daemon` process, which owns the model, the microphone and the windows.
_Avoid_: Server, service

**Backend**:
An Omarchy dictation backend: the program Omarchy's dictation keys call. The settings window also shows a compute backend (Vulkan or CPU); call that the compute backend.
_Avoid_: Plugin, engine

**Theme**:
The colours of the active Omarchy theme, applied live.
_Avoid_: Accent colour, skin

**Dictation Bar**:
The floating surface shown while a dictation is in progress. It takes no focus and no input.
_Avoid_: Overlay, orb, pill

**Vial**:
The Dictation Bar's drawing: a glass vial of blood that moves with the voice level.

**Settings Window**:
The normal window where the user changes settings, manages models and vocabulary, and sees the readiness checks and last transcript.
_Avoid_: Preferences, main window

**Tray**:
Slugtale's StatusNotifierItem icon.
_Avoid_: Menu bar icon

**Settings**:
The user's choices, kept by the daemon in `settings.toml`. The window and the command line change them through the daemon.
_Avoid_: Preferences, config

**Catalog**:
The fixed list of models Slugtale offers to download, each pinned to a revision, size and SHA-256.
_Avoid_: Registry, store

**Readiness Check**:
One requirement for dictation (microphone, typing, clipboard, notifications, model) and whether it is met. A failed requirement blocks dictation; a warning does not.
_Avoid_: Permission check, diagnostic

**Local-Only Processing**:
The promise that audio and transcripts never leave the user's machine.
_Avoid_: Privacy mode, offline mode
