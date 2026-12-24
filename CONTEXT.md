# Slugtale

Slugtale is a local-only voice dictation app. It turns a user's speech into text and types that text into the window they are using.

## Language

**Dictation**:
One press of the dictation key, from the start of recording to the text arriving.
_Avoid_: Speech job, voice note

**Recording**:
The state in which the microphone is open. A recording ends on stop, or by itself after five minutes.
_Avoid_: Listening, capturing

**Transcribing**:
The state after recording, while the model turns the audio into text.
_Avoid_: Processing, decoding

**Transcript**:
The text the model produces for one dictation. It is always complete; there is no partial text.
_Avoid_: Output, result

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
The normal window showing the model, compute backend, hotkey, state and last transcript.
_Avoid_: Preferences, main window

**Tray**:
Slugtale's StatusNotifierItem icon.
_Avoid_: Menu bar icon

**Local-Only Processing**:
The promise that audio and transcripts never leave the user's machine.
_Avoid_: Privacy mode, offline mode
