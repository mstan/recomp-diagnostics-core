/* SPDX-License-Identifier: MIT
 * JSON line commands (recomp_diagnostics/json_command.h). Extracted from the
 * NES cycle host's debug server (nesrecomp runner/cyc/cyc_tcp.c); its replies
 * are byte-for-byte what that server sent. */
#include "recomp_diagnostics/json_command.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *recomp_json_value(const char *line, const char *key)
{
    if (!line || !key) return NULL;
    size_t kl = strlen(key);
    for (const char *p = line; (p = strchr(p, '"')); ++p) {
        if (!strncmp(p + 1, key, kl) && p[1 + kl] == '"') {
            const char *q = p + 2 + kl;
            while (*q == ' ' || *q == '\t') ++q;
            if (*q != ':') continue;
            ++q;
            while (*q == ' ' || *q == '\t') ++q;
            return q;
        }
    }
    return NULL;
}

bool recomp_json_str(const char *line, const char *key, char *out, size_t n)
{
    const char *v = recomp_json_value(line, key);
    if (!v || *v != '"' || !out || !n) return false;
    size_t at = 0;
    for (++v; *v && *v != '"' && at + 1 < n; ++v) {
        if (*v == '\\' && v[1]) {
            ++v;
            out[at++] = *v == 'n' ? '\n' : *v;
        } else {
            out[at++] = *v;
        }
    }
    out[at] = 0;
    return true;
}

bool recomp_json_long(const char *line, const char *key, long *out)
{
    const char *v = recomp_json_value(line, key);
    if (!v || !out) return false;
    if (*v == '"') ++v;
    char *end;
    long x = strtol(v, &end, 0);
    if (end == v) return false;
    *out = x;
    return true;
}

bool recomp_json_bool(const char *line, const char *key, bool *out)
{
    const char *v = recomp_json_value(line, key);
    if (!v || !out) return false;
    if (!strncmp(v, "true", 4) || *v == '1') *out = true;
    else if (!strncmp(v, "false", 5) || *v == '0') *out = false;
    else return false;
    return true;
}

void recomp_json_quote(const char *s, char *out, size_t n)
{
    size_t at = 0;
    if (!out) return;
    if (n < 3) { if (n) out[0] = 0; return; }
    out[at++] = '"';
    for (; s && *s && at + 7 < n; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[at++] = '\\'; out[at++] = (char)c; }
        else if (c == '\n') { out[at++] = '\\'; out[at++] = 'n'; }
        else if (c < 0x20) at += (size_t)snprintf(out + at, n - at, "\\u%04x", c);
        else out[at++] = (char)c;
    }
    out[at++] = '"';
    out[at] = 0;
}

bool recomp_json_request(char *line, char *cmd, size_t cmd_size, long *id)
{
    if (!line) return false;
    size_t n = strlen(line);
    while (n && (line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = 0;
    if (!n) return false;
    if (cmd && cmd_size && !recomp_json_str(line, "cmd", cmd, cmd_size)) snprintf(cmd, cmd_size, "%s", line);
    if (id) {
        *id = 0;
        recomp_json_long(line, "id", id);
    }
    return true;
}

char *recomp_json_ok(long id, const char *fields)
{
    size_t n = (fields ? strlen(fields) : 0) + 64;
    char *b = (char *)malloc(n);
    if (b) snprintf(b, n, "{\"id\":%ld,\"ok\":true%s%s}", id, fields && *fields ? "," : "", fields ? fields : "");
    return b;
}

char *recomp_json_err(long id, const char *message)
{
    char q[512];
    recomp_json_quote(message, q, sizeof(q));
    char *b = (char *)malloc(600);
    if (b) snprintf(b, 600, "{\"id\":%ld,\"ok\":false,\"err\":%s}", id, q);
    return b;
}

bool recomp_json_register(RecompJsonCommands *t, const char *name, const char *summary, RecompJsonHandler handler)
{
    if (!t || !name || !handler || t->count < 0 || t->count >= t->capacity || !t->items) return false;
    RecompJsonCommand *c = &t->items[t->count++];
    c->name = name;
    c->summary = summary ? summary : "";
    c->handler = handler;
    return true;
}

const RecompJsonCommand *recomp_json_find(const RecompJsonCommands *t, const char *name)
{
    if (!t || !name) return NULL;
    for (int i = 0; i < t->count; ++i)
        if (!strcmp(name, t->items[i].name)) return &t->items[i];
    return NULL;
}

char *recomp_json_help_fields(const RecompJsonCommands *t)
{
    size_t cap = 256;
    int count = t ? t->count : 0;
    for (int i = 0; i < count; ++i) cap += strlen(t->items[i].name) + strlen(t->items[i].summary) * 2 + 40;
    char *b = (char *)malloc(cap), q[512];
    if (!b) return NULL;
    size_t at = (size_t)snprintf(b, cap, "\"commands\":[");
    for (int i = 0; i < count; ++i) {
        recomp_json_quote(t->items[i].summary, q, sizeof(q));
        at += (size_t)snprintf(b + at, cap - at, "%s{\"name\":\"%s\",\"summary\":%s}", i ? "," : "", t->items[i].name, q);
    }
    snprintf(b + at, cap - at, "]");
    return b;
}
