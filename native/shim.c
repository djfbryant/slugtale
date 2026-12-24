/*
 * The C side of the Transcriber: owns the transcribe.cpp session and turns its C API into
 * pointer-and-length calls Blood can make. No policy lives here.
 */
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <transcribe.h>

/* The library's default logger is chatty; keep only warnings and errors. */
static void slug_log(transcribe_log_level level, const char *msg, void *userdata) {
    static int show = 0;
    (void)userdata;
    if (level != TRANSCRIBE_LOG_LEVEL_CONT)
        show = level == TRANSCRIBE_LOG_LEVEL_WARN || level == TRANSCRIBE_LOG_LEVEL_ERROR;
    if (show)
        fputs(msg, stderr);
}

/* Copies what fits and returns the full length, so the caller can size its buffer. */
static size_t slug_copy(const char *text, uint8_t *out, size_t cap) {
    size_t len = strlen(text);
    if (cap > 0)
        memcpy(out, text, len < cap ? len : cap);
    return len;
}

/* Returns a session handle (> 0), or the negated transcribe_status. */
int64_t slug_open(const uint8_t *path, size_t path_len) {
    static int log_set = 0;
    if (!log_set) {
        /* Supported only before the first model is loaded. */
        transcribe_log_set(slug_log, NULL);
        log_set = 1;
    }

    char *c_path = malloc(path_len + 1);
    if (c_path == NULL)
        return -(int64_t)TRANSCRIBE_ERR_OOM;
    if (path_len > 0)
        memcpy(c_path, path, path_len);
    c_path[path_len] = '\0';

    struct transcribe_session *session = NULL;
    transcribe_status status = transcribe_open(c_path, NULL, NULL, &session);
    free(c_path);
    return status == TRANSCRIBE_OK ? (int64_t)(intptr_t)session : -(int64_t)status;
}

void slug_close(int64_t handle) {
    transcribe_close((struct transcribe_session *)(intptr_t)handle);
}

int32_t slug_run(int64_t handle, const float *samples, size_t n_samples) {
    if (n_samples > INT_MAX)
        return TRANSCRIBE_ERR_INPUT_TOO_LONG;
    return transcribe_run((struct transcribe_session *)(intptr_t)handle, samples, (int)n_samples, NULL);
}

size_t slug_text(int64_t handle, uint8_t *out, size_t cap) {
    return slug_copy(transcribe_full_text((struct transcribe_session *)(intptr_t)handle), out, cap);
}

size_t slug_backend(int64_t handle, uint8_t *out, size_t cap) {
    const struct transcribe_model *model =
        transcribe_get_model((const struct transcribe_session *)(intptr_t)handle);
    return model == NULL ? 0 : slug_copy(transcribe_model_backend(model), out, cap);
}

size_t slug_status_text(int32_t status, uint8_t *out, size_t cap) {
    return slug_copy(transcribe_status_string(status), out, cap);
}

/*
 * Placement for the dictation bar. pkg/ui reads a staged layer-shell request when it opens a
 * panel, but its multi-window runner offers no way to pass one, so stage it here. The layout
 * matches LayerRequest in pkg/ui/linux/wayland_linux.c (ui v0.0.22).
 */
struct slug_layer_request {
    uint32_t layer, anchors;
    int32_t top, right, bottom, left, zone;
    uint32_t keyboard, output;
};

extern void blood_linux_stage_layer(const struct slug_layer_request *request, uint64_t count);

void slug_anchor_bar(int32_t bottom) {
    const struct slug_layer_request request = {
        .layer = 3,   /* overlay */
        .anchors = 2, /* bottom only: centred horizontally */
        .bottom = bottom,
        .keyboard = 0, /* never takes the keyboard */
        .output = UINT32_MAX,
    };
    blood_linux_stage_layer(&request, 1);
}
