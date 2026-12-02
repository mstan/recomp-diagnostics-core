/* SPDX-License-Identifier: MIT
 * C interface to recomp::diagnostics::DiagnosticSession (session.hpp) for
 * engines written in C: numbered segments on the one bounded ReplayWriter
 * worker, retention by count and checkpoint bytes, eviction of the oldest
 * segment with its state file and sidecars, and the overflow policy.
 *
 * Strings are UTF-8 on every platform (paths included). Every call is made on
 * the producer thread that owns the session; none waits on disk. Calls never
 * throw: a failure stops recording and recomp_diag_session_error() says why.
 * The streaming calls mirror the C++ members of the same names.
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "recomp_diagnostics/replay_c.h" /* RecompReplaySidecar, RecompReplayPart */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecompDiagSession RecompDiagSession;

typedef enum RecompDiagOverflow {
  RECOMP_DIAG_OVERFLOW_RECOVER = 0, /* skip, then a new segment and checkpoint */
  RECOMP_DIAG_OVERFLOW_STOP = 1     /* stop recording with the reason */
} RecompDiagOverflow;

typedef struct RecompDiagSessionOptions {
  const char *root;      /* folder (created); UTF-8 */
  const char *stem;      /* file name prefix, no folder */
  const char *extension; /* segment suffix; NULL keeps ".replay" */
  unsigned digits, first_segment, segment_frames, history_segments;
  size_t queue_bytes, history_bytes, segment_checkpoint_bytes;
  RecompDiagOverflow overflow;
} RecompDiagSessionOptions;

/* DiagnosticSession::streaming_profile: Hashed64 text segments named
 * <root>/<stem>-NNNNNN<extension> from 1, 600 frames each, 360 retained, a
 * 256 MiB checkpoint budget, a 16 MiB queue, stop on overflow. Callers may
 * lower the budgets afterwards. root and stem are borrowed until create. */
void recomp_diag_session_streaming_profile(RecompDiagSessionOptions *options,
                                           const char *root, const char *stem);

/* Null only when out of memory. A session that could not start (no worker,
 * an invalid stem, a folder that cannot be created) is returned not
 * recording, with its reason in recomp_diag_session_error. */
RecompDiagSession *recomp_diag_session_create(const RecompDiagSessionOptions *options);
/* Drains accepted work (no time limit), joins the worker and frees. Returns
 * the sticky error text, or null; it stays valid until the next destroy. */
const char *recomp_diag_session_destroy(RecompDiagSession *session);

/* Opens the next segment: <path> with `header`, its .state file, then the
 * copies (source copied if present) and inline texts, whose dest strings are
 * suffixes of the new segment's path. Evicts the oldest segments past the
 * count limit. Ends an open segment first. */
bool recomp_diag_session_begin(RecompDiagSession *session, const char *header,
                               const RecompReplaySidecar *copies, size_t copy_count,
                               const RecompReplaySidecar *inline_texts, size_t inline_count);
/* The number the next begin opens. */
unsigned recomp_diag_session_next_segment(const RecompDiagSession *session);
/* A checkpoint with its S record / the segment's whole .state file without
 * one. Both are charged to the budget, evicting older segments to fit. */
bool recomp_diag_session_snapshot(RecompDiagSession *session, const void *data, size_t size, char kind);
bool recomp_diag_session_snapshot_raw(RecompDiagSession *session, const void *data, size_t size);
bool recomp_diag_session_line(RecompDiagSession *session, const char *text);
bool recomp_diag_session_frame(RecompDiagSession *session, uint64_t frame,
                               const RecompReplayPart *parts, unsigned count);
bool recomp_diag_session_end(RecompDiagSession *session);
/* Segment policy: completed_frame counts rows; needs_segment is true with no
 * open segment, at segment_frames rows, or (at a new epoch) when the new
 * checkpoint would not fit the segment's checkpoint budget. */
void recomp_diag_session_completed_frame(RecompDiagSession *session);
bool recomp_diag_session_needs_segment(const RecompDiagSession *session, uint64_t epoch,
                                       size_t checkpoint_estimate);
void recomp_diag_session_accept_epoch(RecompDiagSession *session, uint64_t epoch);
/* False during a recoverable gap (RECOVER) until the queue has room again. */
bool recomp_diag_session_ready(RecompDiagSession *session);

bool recomp_diag_session_recording(const RecompDiagSession *session);
bool recomp_diag_session_segment_open(const RecompDiagSession *session);
unsigned recomp_diag_session_segment(const RecompDiagSession *session);
unsigned recomp_diag_session_oldest_segment(const RecompDiagSession *session);
uint64_t recomp_diag_session_gaps(const RecompDiagSession *session);
/* The current segment's path into out (UTF-8, forward slashes); false when
 * it does not fit. */
bool recomp_diag_session_segment_path(const RecompDiagSession *session, char *out, size_t size);
/* Null while healthy. Valid until the next call on the session. */
const char *recomp_diag_session_error(const RecompDiagSession *session);
void recomp_diag_session_stop(RecompDiagSession *session, const char *reason);

/* A bug-report ZIP of the newest segments, the session log (flat blob
 * sessions), the caller's state bytes, an ARGB screenshot and text, written
 * by the worker. The path it will have goes into out; false when refused. */
bool recomp_diag_session_report(RecompDiagSession *session, const void *state, size_t state_size,
                                const uint32_t *pixels, unsigned width, unsigned height,
                                const char *text, char *out, size_t out_size);

/* ---- folders and environment, UTF-8 on every platform ---- */

/* Creates `folder` (and parents), proves a file can be created in it, and
 * writes its absolute form (forward slashes) into out. */
bool recomp_diag_prepare_folder(const char *folder, char *out, size_t out_size);
/* An environment variable as UTF-8 (Windows keeps them in UTF-16). False when
 * unset, empty or too long for out. */
bool recomp_diag_getenv(const char *name, char *out, size_t out_size);

#ifdef __cplusplus
}
#endif
