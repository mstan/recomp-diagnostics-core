/* SPDX-License-Identifier: MIT
 * JSON line commands for a diagnostics server (diagnostics_server.h raw
 * handler): one request per line, {"cmd":"name","id":7,...} or a bare command
 * name; one reply per line, {"id":7,"ok":true,...} or
 * {"id":7,"ok":false,"err":"..."}. This is the request reading, reply
 * formatting, command table and "help" listing engines share; the engine
 * keeps its transport, its commands and what they do.
 *
 * The field readers are deliberately small, not a JSON parser: a key is found
 * where it appears as "key" followed by ':' (spaces and tabs allowed), at any
 * depth. Plain C99, no allocation except where a function says it returns a
 * malloc'd string (free it with free()).
 */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

/* ---- request fields ---- */

/* The first character of key's value (after ':' and spaces), or null. */
const char *recomp_json_value(const char *line, const char *key);
/* A string member, unescaping \x to x and \n to a newline; truncated to n-1. */
bool recomp_json_str(const char *line, const char *key, char *out, size_t n);
/* A number member (strtol base 0: decimal, 0x hex, leading 0 octal), also
 * when written as a string ("0x300"). */
bool recomp_json_long(const char *line, const char *key, long *out);
/* true / false, or 1 / 0. */
bool recomp_json_bool(const char *line, const char *key, bool *out);

/* `s` as a JSON string literal (quotes, \" \\ \n, other control characters
 * as \u00XX), truncated to fit n. */
void recomp_json_quote(const char *s, char *out, size_t n);

/* Prepares one received line in place: strips trailing CR and spaces. False
 * for an empty line. cmd is the "cmd" member, or else the whole line; id is
 * the "id" member, or 0. */
bool recomp_json_request(char *line, char *cmd, size_t cmd_size, long *id);

/* ---- replies (malloc'd, no newline; null when out of memory) ---- */

/* {"id":N,"ok":true} or {"id":N,"ok":true,<fields>}; fields are members
 * without braces ("\"frame\":3") or null. */
char *recomp_json_ok(long id, const char *fields);
/* {"id":N,"ok":false,"err":<message quoted>}; the quoted message is cut to 511 bytes. */
char *recomp_json_err(long id, const char *message);

/* ---- the command table ---- */

typedef void (*RecompJsonHandler)(int id, const char *line);
typedef struct RecompJsonCommand {
  const char *name, *summary; /* borrowed for the table's life */
  RecompJsonHandler handler;
} RecompJsonCommand;
typedef struct RecompJsonCommands {
  RecompJsonCommand *items; /* caller storage */
  int count, capacity;
} RecompJsonCommands;

/* False when the table is full. Later registrations of a name are shadowed
 * by the first. */
bool recomp_json_register(RecompJsonCommands *table, const char *name, const char *summary,
                          RecompJsonHandler handler);
const RecompJsonCommand *recomp_json_find(const RecompJsonCommands *table, const char *name);
/* "commands":[{"name":"...","summary":"..."},...] in registration order:
 * the fields of a "help" reply. */
char *recomp_json_help_fields(const RecompJsonCommands *table);

#ifdef __cplusplus
}
#endif
