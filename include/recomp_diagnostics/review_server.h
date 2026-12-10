#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecompReviewServer RecompReviewServer;
typedef struct RecompReviewStatus {
    const char *phase; /* starting/preparing/ready/running/paused/exited */
    const char *scene; /* none/pending/restored/cold_start/failed/route_done */
    bool scripted_input, paused;
    uint64_t frame;
} RecompReviewStatus;
typedef struct RecompReviewConfig {
    const char *engine;
    const char *build_json; /* JSON object of build identity strings */
    const char *prepare; /* in_process / at_launch / none */
    const char *restart; /* reprepare / relaunch / relaunch_owner_play */
    const char *capture_views_json; /* optional JSON array, default ["presented"] */
    void *user;
    void (*status)(void *, RecompReviewStatus *);
    /* Accept/enqueue preparation and return. Completion is reported by status.
       args_json is borrowed only until this callback returns. */
    bool (*prepare_case)(void *, const char *case_id, const char *mode,
                         const char *args_json, char *error, size_t error_size);
    bool (*pause)(void *, char *error, size_t error_size);
    /* Must release ALL scripted button/touch/pointer overrides before success. */
    bool (*resume)(void *, char *error, size_t error_size);
    bool (*capture_png)(void *, const char *path, const char *view,
                        char *error, size_t error_size);
    /* Called only after quit reply has drained to this client's socket.
       Set the engine's normal shutdown request; do not destroy this server here. */
    void (*request_quit)(void *);
} RecompReviewConfig;
/* Developer builds ONLY. Absent RECOMP_REVIEW_ENDPOINT_FILE: returns NULL with
   empty error, no socket/file/callback. Present: binds loopback port 0 and
   atomically publishes pid/port/protocol/session. Config strings must outlive
   the instance. No background threads and no autonomous changes on disconnect. */
RecompReviewServer *recomp_review_create_from_env(const RecompReviewConfig *,
                                                 char *error, size_t error_size);
/* Poll on runtime owner thread, including while paused/preparing. Do not poll
   before owner launcher Play. Every callback executes on that same thread. */
void recomp_review_poll(RecompReviewServer *);
void recomp_review_destroy(RecompReviewServer *);
/* Decode a string field from prepare args with the facade's same bounded JSON
   parser. 1=decoded, 0=field absent, -1=invalid/wrong type/insufficient space.
   This keeps thin C/Rust engine bindings from each implementing a JSON parser. */
int recomp_review_json_string(const char *json, const char *key, char *output, size_t size);
/* Same return convention for an unsigned JSON integer (no fraction/exponent). */
int recomp_review_json_uint64(const char *json, const char *key, uint64_t *output);
/* Read a review environment value as UTF-8 (including Windows Unicode paths).
   1=nonempty value, 0=absent/empty, -1=invalid/insufficient output. */
int recomp_review_environment(const char *name, char *output, size_t size);
/* For at_launch engines: after normal launcher Play, decode the panel's
   RECOMP_REVIEW_CASE envelope and invoke prepare_case once, before loading a
   route/state. Uses the same Unicode environment reader and JSON parser.
   No endpoint environment or case: success without a callback or socket. */
bool recomp_review_prepare_from_env(const RecompReviewConfig *, char *error, size_t error_size);
/* Optional shared capture encoder: caller supplies real owner-thread RGBA8
   pixels. No renderer/SDL dependency and no discovery of game input files. */
bool recomp_review_write_png_rgba(const char *path, unsigned width, unsigned height,
                                  const unsigned char *pixels, size_t pitch,
                                  char *error, size_t error_size);
#ifdef __cplusplus
}
#endif
