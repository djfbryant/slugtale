# Audible and Visible Dictation Feedback

> Superseded by ADR-0029 (Blood rewrite).

Slugtale will provide audible start/stop sounds and a small on-screen dictation bar while recording. The bar will show an animated recording indicator plus stop and cancel controls, with Escape also cancelling dictation; it will not show live transcription text in v1.

**Escape is only armed once the system has registered it.** Slugtale records that bare Escape is global only after the registration itself succeeds, so a refused registration leaves it unarmed and the next activation tries again. Recording the decision first would let a failed first registration look complete: the next start would skip the registration and run with no global Escape, which is precisely the uncancellable dictation this ADR exists to prevent. A failed unregistration is treated the same way — the app still believes Escape is global, because the system does, so the request stays retryable.

**Cancel after text has already been inserted.** Once a dictation can insert text before it ends (ADR-0015), Escape can arrive after some of that dictation is already in the user's document. Cancel discards the un-inserted remainder — the audio not yet transcribed and any Dictation Segment still queued — and stops recording. It does not attempt to remove text that has already been inserted. Slugtale would have to synthesize deletions to do that, guessing at a caret the user may have moved and at an app that may have reflowed the text; a wrong guess deletes the user's own writing, which is far worse than leaving a paragraph the user can undo themselves. Cancel is therefore "stop, and write nothing more", and the user's own undo owns anything already written.

Because a transcription can take seconds, "write nothing more" also covers a segment that was already decoding when Escape arrived: it finishes decoding and then types nothing, rescues nothing, and counts nothing toward Usage (ADR-0026).

**The bar keeps reading as recording during a pause flush.** Transcription can now run while the microphone is still live, but the bar continues to show the recording state throughout, because recording is what is still true and what the user needs to know. The transcribing state remains reserved for after Stop, when the bar stays up until every segment has landed.
