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
#include <transcribe/vad.h>
#include <wayland-client.h>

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

#define SLUG_MAX_TERMS 200

/*
 * `language` is a code or empty. `vocabulary` holds one term per line and is passed on only to a
 * model that takes it.
 */
int32_t slug_run(int64_t handle, const float *samples, size_t n_samples, const uint8_t *language,
                 size_t language_len, const uint8_t *vocabulary, size_t vocabulary_len) {
    if (n_samples > INT_MAX)
        return TRANSCRIBE_ERR_INPUT_TOO_LONG;
    struct transcribe_session *session = (struct transcribe_session *)(intptr_t)handle;
    struct transcribe_run_params params;
    transcribe_run_params_init(&params);

    char code[16];
    if (language_len > 0 && language_len < sizeof(code)) {
        memcpy(code, language, language_len);
        code[language_len] = '\0';
        params.language = code;
    }

    char *terms = NULL;
    const char *list[SLUG_MAX_TERMS];
    if (vocabulary_len > 0 &&
        transcribe_model_supports(transcribe_get_model(session), TRANSCRIBE_FEATURE_VOCABULARY)) {
        terms = malloc(vocabulary_len + 1);
        if (terms == NULL)
            return TRANSCRIBE_ERR_OOM;
        memcpy(terms, vocabulary, vocabulary_len);
        terms[vocabulary_len] = '\0';
        int count = 0;
        for (char *term = strtok(terms, "\n"); term != NULL && count < SLUG_MAX_TERMS;
             term = strtok(NULL, "\n"))
            list[count++] = term;
        params.vocabulary = list;
        params.n_vocabulary = count;
    }

    int32_t status = transcribe_run(session, samples, (int)n_samples, &params);
    free(terms);
    return status;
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

void slug_anchor_bar(uint32_t anchors, int32_t bottom, int32_t side, uint32_t output) {
    const struct slug_layer_request request = {
        .layer = 3,   /* overlay */
        .anchors = anchors, /* bottom alone is centred horizontally */
        .left = side,
        .right = side,
        .bottom = bottom,
        .keyboard = 0, /* never takes the keyboard */
        .output = output,
    };
    blood_linux_stage_layer(&request, 1);
}

/* --- Speech detection (Silero VAD) --- */

struct slug_vad {
    struct transcribe_model *model;
    struct transcribe_vad_session *session;
};

/* Returns a handle (> 0), or 0 when the file is not a usable speech detector. */
int64_t slug_vad_open(const uint8_t *path, size_t path_len) {
    char *c_path = malloc(path_len + 1);
    struct slug_vad *vad = calloc(1, sizeof(*vad));
    if (c_path == NULL || vad == NULL)
        goto fail;
    memcpy(c_path, path, path_len);
    c_path[path_len] = '\0';

    struct transcribe_model_load_params params;
    transcribe_model_load_params_init(&params);
    /* Tiny, and run every 32 ms: the GPU would only add overhead. */
    params.backend = TRANSCRIBE_BACKEND_CPU;
    if (transcribe_model_load_file(c_path, &params, &vad->model) != TRANSCRIBE_OK)
        goto fail;
    if (transcribe_vad_session_init(vad->model, NULL, &vad->session) != TRANSCRIBE_OK) {
        transcribe_model_free(vad->model);
        goto fail;
    }
    free(c_path);
    return (int64_t)(intptr_t)vad;
fail:
    free(c_path);
    free(vad);
    return 0;
}

void slug_vad_close(int64_t handle) {
    struct slug_vad *vad = (struct slug_vad *)(intptr_t)handle;
    transcribe_vad_session_free(vad->session);
    transcribe_model_free(vad->model);
    free(vad);
}

void slug_vad_reset(int64_t handle) {
    transcribe_vad_stream_reset(((struct slug_vad *)(intptr_t)handle)->session);
}

/* Feeds whole frames; writes one probability per frame and returns how many. */
size_t slug_vad_score(int64_t handle, const float *samples, size_t n_samples, float *probs, size_t cap) {
    struct slug_vad *vad = (struct slug_vad *)(intptr_t)handle;
    if (n_samples > INT_MAX ||
        transcribe_vad_stream_feed(vad->session, samples, (int)n_samples) != TRANSCRIBE_OK)
        return 0;
    struct transcribe_vad_result result;
    transcribe_vad_result_init(&result);
    if (transcribe_vad_get_result(vad->session, &result) != TRANSCRIBE_OK || result.n_probs <= 0)
        return 0;
    size_t count = (size_t)result.n_probs < cap ? (size_t)result.n_probs : cap;
    memcpy(probs, transcribe_vad_probs(vad->session), count * sizeof(float));
    return count;
}

/* --- Wayland outputs --- */

#define SLUG_MAX_OUTPUTS 8

struct slug_output {
    struct wl_output *output;
    char name[64];
};

struct slug_outputs_found {
    struct slug_output items[SLUG_MAX_OUTPUTS];
    int count;
};

static void output_geometry(void *d, struct wl_output *o, int32_t x, int32_t y, int32_t pw, int32_t ph,
                            int32_t subpixel, const char *make, const char *model, int32_t transform) {
    (void)d, (void)o, (void)x, (void)y, (void)pw, (void)ph, (void)subpixel, (void)make, (void)model,
        (void)transform;
}
static void output_mode(void *d, struct wl_output *o, uint32_t flags, int32_t w, int32_t h, int32_t refresh) {
    (void)d, (void)o, (void)flags, (void)w, (void)h, (void)refresh;
}
static void output_done(void *d, struct wl_output *o) { (void)d, (void)o; }
static void output_scale(void *d, struct wl_output *o, int32_t factor) { (void)d, (void)o, (void)factor; }
static void output_name(void *d, struct wl_output *o, const char *name) {
    (void)o;
    struct slug_output *item = d;
    snprintf(item->name, sizeof(item->name), "%s", name);
}
static void output_description(void *d, struct wl_output *o, const char *text) {
    (void)d, (void)o, (void)text;
}

static const struct wl_output_listener output_listener = {
    output_geometry, output_mode, output_done, output_scale, output_name, output_description,
};

static void found_global(void *d, struct wl_registry *registry, uint32_t id, const char *interface,
                         uint32_t version) {
    struct slug_outputs_found *found = d;
    if (strcmp(interface, "wl_output") != 0 || version < 4 || found->count >= SLUG_MAX_OUTPUTS)
        return;
    struct slug_output *item = &found->items[found->count++];
    item->output = wl_registry_bind(registry, id, &wl_output_interface, 4);
    wl_output_add_listener(item->output, &output_listener, item);
}
static void lost_global(void *d, struct wl_registry *registry, uint32_t id) { (void)d, (void)registry, (void)id; }

static const struct wl_registry_listener registry_listener = {found_global, lost_global};

/* The outputs' names, one per line, in registry order, which is how `ui` indexes them. */
size_t slug_outputs(uint8_t *out, size_t cap) {
    struct wl_display *display = wl_display_connect(NULL);
    if (display == NULL)
        return 0;
    struct slug_outputs_found found = {0};
    struct wl_registry *registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registry_listener, &found);
    wl_display_roundtrip(display);
    wl_display_roundtrip(display);

    size_t len = 0;
    for (int i = 0; i < found.count; i++) {
        const char *name = found.items[i].name;
        size_t n = strlen(name);
        if (len + n + 1 <= cap) {
            memcpy(out + len, name, n);
            out[len + n] = '\n';
            len += n + 1;
        }
        wl_output_destroy(found.items[i].output);
    }
    wl_registry_destroy(registry);
    wl_display_disconnect(display);
    return len;
}
