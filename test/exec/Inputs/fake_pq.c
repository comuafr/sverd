/* What `std/postgres.sverd` uses of libpq, without a server: each statement
 * says what comes back. It shows what a real one does rarely (an error in the
 * middle of the rows), and counts what is not given back.
 *
 *   rows N      N rows: int4, float8, text, bytea, bool; the third has NULLs
 *   fail N      N rows, then an error
 *   copy        the answer of a COPY
 *   args        one row: the arguments, as texts
 *   anything else: no row */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { int status, row, n; char *text[8]; int null[8]; unsigned type[8]; } Result;
typedef struct { char kind[16]; int left, row, failing, sent, ended; Result *args; int cancelled; } Conn;
static int Conns, Results, Cancels;

static void report(void) {
  printf("left: %d connections, %d results; %d cancelled\n", Conns, Results, Cancels);
}
Conn *PQconnectdb(const char *info) {
  static int once;
  if (!once++)
    atexit(report);
  Conn *c = calloc(1, sizeof *c);
  ++Conns;
  c->ended = strstr(info, "nowhere") != 0;
  return c;
}
int PQstatus(Conn *c) { return c->ended; }
char *PQerrorMessage(Conn *c) { return c->sent ? "another command is already in progress\n" : "could not connect to server\n"; }
void PQfinish(Conn *c) { --Conns; free(c); }
int PQsetClientEncoding(Conn *c, const char *name) { return strcmp(name, "UTF8") != 0; }

static Result *result(int status) {
  Result *r = calloc(1, sizeof *r);
  r->status = status;
  ++Results;
  return r;
}
static void add(Result *r, unsigned type, const char *text) {
  r->type[r->n] = type;
  r->null[r->n] = text == 0;
  r->text[r->n++] = strdup(text ? text : "");
}
int PQsendQueryParams(Conn *c, const char *sql, int n, const unsigned *types, const char *const *values,
                      const int *lengths, const int *formats, int format) {
  if (c->sent || format)
    return 0;
  c->sent = 1;
  c->row = c->left = 0;
  sscanf(sql, "%15s %d", c->kind, &c->left);
  c->failing = !strcmp(c->kind, "fail");
  if (!strcmp(c->kind, "args")) {
    c->args = result(9);
    for (int i = 0; i < n; ++i) {
      char t[64];
      if (formats[i])
        snprintf(t, sizeof t, "%u:%d:%.*s", types[i], lengths[i], lengths[i], values[i]);
      add(c->args, 25, formats[i] ? t : values[i]);
    }
  }
  return 1;
}
int PQsetSingleRowMode(Conn *c) { return 1; }
Result *PQgetResult(Conn *c) {
  if (!c->sent)
    return 0;
  if (!strcmp(c->kind, "copy"))
    return result(4); /* for ever, as the real one */
  if (c->args) {
    Result *r = c->args;
    c->args = 0;
    return r;
  }
  if (c->cancelled) {
    c->cancelled = c->left = c->failing = 0;
    return result(7);
  }
  if (c->left > 0) {
    Result *r = result(9);
    char t[32];
    --c->left;
    ++c->row;
    snprintf(t, sizeof t, "%d", c->row);
    add(r, 23, t);
    snprintf(t, sizeof t, "%g", 0.5 * c->row);
    add(r, 701, c->row == 3 ? 0 : c->row == 4 ? "-Infinity" : t);
    add(r, 25, c->row == 3 ? 0 : "caf\xc3\xa9");
    add(r, 17, "\\x00ff7a");
    add(r, 16, c->row % 2 ? "t" : "f");
    return r;
  }
  if (c->failing) {
    c->failing = 0;
    return result(7);
  }
  if (c->kind[0]) {
    c->kind[0] = 0;
    return result(2);
  }
  c->sent = 0;
  return 0;
}
Result *PQexec(Conn *c, const char *sql) {
  return result(!strncmp(sql, "copy", 4) ? 4 : !strncmp(sql, "bad", 3) ? 7 : 1);
}
int PQresultStatus(Result *r) { return r->status; }
char *PQresultErrorMessage(Result *r) { return r->status == 7 ? "ERROR:  division by zero\n" : ""; }
void PQclear(Result *r) {
  for (int i = 0; i < r->n; ++i)
    free(r->text[i]);
  --Results;
  free(r);
}
int PQntuples(Result *r) { return r->status == 9; }
int PQnfields(Result *r) { return r->n; }
unsigned PQftype(Result *r, int j) { return r->type[j]; }
int PQgetisnull(Result *r, int i, int j) { return r->null[j]; }
char *PQgetvalue(Result *r, int i, int j) { return r->text[j]; }
int PQgetlength(Result *r, int i, int j) { return (int)strlen(r->text[j]); }
Conn **PQgetCancel(Conn *c) {
  Conn **k = malloc(sizeof *k);
  *k = c;
  return k;
}
int PQcancel(Conn **k, char *text, int n) {
  ++Cancels;
  (*k)->cancelled = 1;
  return 1;
}
void PQfreeCancel(Conn **k) { free(k); }
