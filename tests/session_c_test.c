/* SPDX-License-Identifier: MIT
 * recomp_diagnostics/session_c.h from plain C: the streaming profile, segment
 * files and suffix sidecars, raw checkpoints, retention by count and bytes,
 * stop-on-overflow, reports, and the UTF-8 folder/environment helpers. */
#include "recomp_diagnostics/session_c.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static long file_size(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

static void read_text(const char *path, char *out, size_t n)
{
    FILE *f = fopen(path, "rb");
    size_t got = f ? fread(out, 1, n - 1, f) : 0;
    out[got] = 0;
    if (f) fclose(f);
}

static void seg(char *out, size_t n, const char *root, unsigned id, const char *suffix)
{
    snprintf(out, n, "%s/run-%06u.cycreplay%s", root, id, suffix);
}

int main(void)
{
    char root[1024], p[1200], text[4096];
    snprintf(root, sizeof root, "session-c-%ld", (long)time(NULL));
    CHECK(recomp_diag_prepare_folder(root, root, sizeof root));
    CHECK(strchr(root, '\\') == NULL);

    RecompDiagSessionOptions o;
    recomp_diag_session_streaming_profile(&o, root, "run");
    CHECK(o.segment_frames == 600 && o.history_segments == 360 && o.digits == 6 && o.first_segment == 1);
    CHECK(o.history_bytes == 256u * 1024u * 1024u && o.queue_bytes == 16u * 1024u * 1024u);
    CHECK(o.overflow == RECOMP_DIAG_OVERFLOW_STOP && o.extension == NULL);

    /* a sidecar source to copy */
    char cfg[1200];
    snprintf(cfg, sizeof cfg, "%s/config.ini", root);
    FILE *f = fopen(cfg, "wb");
    CHECK(f);
    fputs("[Display]\n", f);
    fclose(f);

    o.extension = ".cycreplay";
    o.segment_frames = 2;
    o.history_segments = 2;
    o.history_bytes = 24;
    RecompDiagSession *s = recomp_diag_session_create(&o);
    CHECK(s && recomp_diag_session_recording(s) && !recomp_diag_session_error(s));
    CHECK(recomp_diag_session_next_segment(s) == 1);
    CHECK(recomp_diag_session_needs_segment(s, 0, 0));
    const RecompReplaySidecar copies[] = { { cfg, ".config.ini" }, { "", ".mods.toml" } };
    const RecompReplaySidecar texts[] = { { "effective=1\n", ".effective.txt" } };
    for (unsigned id = 1; id <= 4; ++id) {
        char header[64];
        snprintf(header, sizeof header, "CYCREPLAY 2\nSEGMENT %u\nBEGIN\n", id);
        CHECK(recomp_diag_session_next_segment(s) == id);
        CHECK(recomp_diag_session_begin(s, header, copies, 2, texts, 1));
        CHECK(recomp_diag_session_segment(s) == id && recomp_diag_session_segment_open(s));
        CHECK(recomp_diag_session_snapshot_raw(s, "checkpt!", 8));   /* 8 bytes each: three fit 24 */
        CHECK(recomp_diag_session_line(s, "I 0 00 00\n"));
        recomp_diag_session_completed_frame(s);
        CHECK(!recomp_diag_session_needs_segment(s, 0, 0));
        CHECK(recomp_diag_session_line(s, "I 1 00 00\n"));
        recomp_diag_session_completed_frame(s);
        CHECK(recomp_diag_session_needs_segment(s, 0, 0));
        CHECK(recomp_diag_session_segment_path(s, p, sizeof p));
        seg(text, sizeof text, root, id, "");
        CHECK(!strcmp(p, text));
    }
    CHECK(recomp_diag_session_end(s));
    CHECK(recomp_diag_session_oldest_segment(s) == 3);   /* two retained */
    char report[1200];
    const unsigned px[4] = { 0xFF0000u, 0x00FF00u, 0x0000FFu, 0xFFFFFFu };
    CHECK(recomp_diag_session_report(s, "state", 5, px, 2, 2, "why", report, sizeof report));
    CHECK(recomp_diag_session_destroy(s) == NULL);

    for (unsigned id = 1; id <= 4; ++id) {
        bool kept = id >= 3;
        seg(p, sizeof p, root, id, "");
        CHECK((file_size(p) > 0) == kept);
        seg(p, sizeof p, root, id, ".state");
        CHECK(file_size(p) == (kept ? 8 : -1));
        seg(p, sizeof p, root, id, ".config.ini");
        CHECK(file_size(p) == (kept ? 10 : -1));
        seg(p, sizeof p, root, id, ".mods.toml");
        CHECK(file_size(p) == -1);
        seg(p, sizeof p, root, id, ".effective.txt");
        CHECK((file_size(p) > 0) == kept);
    }
    seg(p, sizeof p, root, 4, "");
    read_text(p, text, sizeof text);
    CHECK(!strcmp(text, "CYCREPLAY 2\nSEGMENT 4\nBEGIN\nI 0 00 00\nI 1 00 00\n"));   /* raw checkpoint: no S record */
    CHECK(file_size(report) > 0);

    /* stop on overflow: a full queue stops recording with its reason */
    RecompDiagSessionOptions small;
    recomp_diag_session_streaming_profile(&small, root, "full");
    small.queue_bytes = 4096;
    s = recomp_diag_session_create(&small);
    CHECK(s && recomp_diag_session_begin(s, "H\n", NULL, 0, NULL, 0));
    CHECK(!recomp_diag_session_snapshot_raw(s, text, 3000));   /* over half the queue */
    CHECK(!recomp_diag_session_recording(s) && recomp_diag_session_error(s));
    CHECK(!recomp_diag_session_line(s, "late\n"));
    CHECK(recomp_diag_session_destroy(s) != NULL);

    /* an unusable stem: returned, not recording, with a reason */
    RecompDiagSessionOptions bad;
    recomp_diag_session_streaming_profile(&bad, root, "a/b");
    s = recomp_diag_session_create(&bad);
    CHECK(s && !recomp_diag_session_recording(s) && recomp_diag_session_error(s));
    CHECK(!recomp_diag_session_begin(s, "H\n", NULL, 0, NULL, 0));
    recomp_diag_session_destroy(s);

    /* environment as UTF-8 */
#ifdef _WIN32
    CHECK(SetEnvironmentVariableW(L"RECOMP_DIAG_TEST_ENV", L"café"));
    CHECK(recomp_diag_getenv("RECOMP_DIAG_TEST_ENV", text, sizeof text) && !strcmp(text, "caf\xc3\xa9"));
    CHECK(!recomp_diag_getenv("RECOMP_DIAG_TEST_ENV", text, 5));
#else
    CHECK(setenv("RECOMP_DIAG_TEST_ENV", "caf\xc3\xa9", 1) == 0);
    CHECK(recomp_diag_getenv("RECOMP_DIAG_TEST_ENV", text, sizeof text) && !strcmp(text, "caf\xc3\xa9"));
#endif
    CHECK(!recomp_diag_getenv("RECOMP_DIAG_TEST_UNSET", text, sizeof text));
    CHECK(!recomp_diag_prepare_folder("", text, sizeof text));
    puts("session_c ok");
    return 0;
}
