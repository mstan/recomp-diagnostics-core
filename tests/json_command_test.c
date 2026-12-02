/* SPDX-License-Identifier: MIT
 * recomp_diagnostics/json_command.h: field readers, request preparation,
 * replies and the help listing, byte for byte. Plain C. */
#include "recomp_diagnostics/json_command.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static int s_called;
static void ping(int id, const char *line) { (void)line; s_called = id; }
static void other(int id, const char *line) { (void)id; (void)line; s_called = -1; }

static void same(char *got, const char *want)
{
    CHECK(got);
    if (strcmp(got, want)) { fprintf(stderr, "got  %s\nwant %s\n", got, want); exit(1); }
    free(got);
}

int main(void)
{
    const char *req = "{\"cmd\":\"read_ram\", \"addr\" : \"0x300\",\"len\":16,\"id\":7,"
                      "\"on\":true,\"off\":0,\"text\":\"a\\\"b\\nc\",\"nested\":{\"deep\":5},\"notkey\" 3}";
    char s[64];
    long n = 0;
    bool b = false;
    CHECK(recomp_json_str(req, "cmd", s, sizeof s) && !strcmp(s, "read_ram"));
    CHECK(recomp_json_long(req, "addr", &n) && n == 0x300);
    CHECK(recomp_json_long(req, "len", &n) && n == 16);
    CHECK(recomp_json_long(req, "deep", &n) && n == 5);
    CHECK(!recomp_json_long(req, "notkey", &n));
    CHECK(!recomp_json_long(req, "missing", &n));
    CHECK(!recomp_json_str(req, "len", s, sizeof s));
    CHECK(recomp_json_bool(req, "on", &b) && b);
    CHECK(recomp_json_bool(req, "off", &b) && !b);
    CHECK(!recomp_json_bool(req, "cmd", &b));
    CHECK(recomp_json_str(req, "text", s, sizeof s) && !strcmp(s, "a\"b\nc"));
    CHECK(recomp_json_str(req, "cmd", s, 5) && !strcmp(s, "read"));

    char q[32];
    recomp_json_quote("say \"hi\"\n\t\\", q, sizeof q);
    CHECK(!strcmp(q, "\"say \\\"hi\\\"\\n\\u0009\\\\\""));
    recomp_json_quote("abcdefghijklmnopqrstuvwxyz", q, 12);
    CHECK(!strcmp(q, "\"abcd\""));
    recomp_json_quote(NULL, q, sizeof q);
    CHECK(!strcmp(q, "\"\""));

    char line[64], cmd[16];
    long id = 99;
    strcpy(line, "ping \r");
    CHECK(recomp_json_request(line, cmd, sizeof cmd, &id) && !strcmp(cmd, "ping") && id == 0 && !strcmp(line, "ping"));
    strcpy(line, "{\"cmd\":\"state\",\"id\":12}\r");
    CHECK(recomp_json_request(line, cmd, sizeof cmd, &id) && !strcmp(cmd, "state") && id == 12);
    strcpy(line, " \r");
    CHECK(!recomp_json_request(line, cmd, sizeof cmd, &id));

    same(recomp_json_ok(7, NULL), "{\"id\":7,\"ok\":true}");
    same(recomp_json_ok(7, ""), "{\"id\":7,\"ok\":true}");
    same(recomp_json_ok(3, "\"frame\":42"), "{\"id\":3,\"ok\":true,\"frame\":42}");
    same(recomp_json_err(0, "unknown command (try help)"), "{\"id\":0,\"ok\":false,\"err\":\"unknown command (try help)\"}");

    RecompJsonCommand items[2];
    RecompJsonCommands table = { items, 0, 2 };
    CHECK(recomp_json_register(&table, "ping", "liveness; \"frame\"", ping));
    CHECK(recomp_json_register(&table, "other", NULL, other));
    CHECK(!recomp_json_register(&table, "full", "", ping));
    const RecompJsonCommand *c = recomp_json_find(&table, "ping");
    CHECK(c && c->handler == ping);
    c->handler(5, "ping");
    CHECK(s_called == 5);
    CHECK(!recomp_json_find(&table, "nope"));
    same(recomp_json_help_fields(&table),
         "\"commands\":[{\"name\":\"ping\",\"summary\":\"liveness; \\\"frame\\\"\"},{\"name\":\"other\",\"summary\":\"\"}]");
    RecompJsonCommands empty = { NULL, 0, 0 };
    same(recomp_json_help_fields(&empty), "\"commands\":[]");
    puts("json_command ok");
    return 0;
}
