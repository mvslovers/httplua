/*
 * tstsysfn.c - #76: os.cmd, os.herc, os.storage, os.execute and os.wtor are
 * disabled unless the server configuration enables them.
 *
 * Drives the REAL functions httplua.c calls: src/sysfunc.c is #included
 * below. The TU brings the lock and the console itself (the host has no
 * libc370), and a Lua API that only records what is done to the "os" table.
 */
#include <stdio.h>
#include <string.h>

#include <mbtcheck.h>

#include "lua.h"

/* ---- the lock and the console sysfunc.c sees --------------------------- */
#define LOCK_EXC 0

static int locked;            /* depth */
static int locks;             /* calls of lock() */
static int *race_state;       /* set while "waiting" for the lock ... */
static int race_value;        /* ... to this: another request was first */
static int messages;
static char message[256];

static int lock(void *thing, int read) {
  (void)thing;
  (void)read;
  locks++;
  locked++;
  if (race_state) {
    *race_state = race_value;
    race_state = NULL;
  }
  return 0;
}

static int unlock(void *thing, int read) {
  (void)thing;
  (void)read;
  locked--;
  return 0;
}

static void wtof(const char *fmt, ...) {
  messages++;
  snprintf(message, sizeof(message), "%s", fmt);
}

/* ---- the Lua API sysfunc.c sees ---------------------------------------- */
static char table[16];        /* the global that was asked for */
static lua_CFunction pushed;  /* the C function on top, NULL if none */
static int depth;             /* values sysfunc.c left on the stack */
static unsigned fields;
static char field[8][16];
static lua_CFunction value[8];
static int nils;
static char text[80];

int lua_getglobal(lua_State *L, const char *name) {
  (void)L;
  snprintf(table, sizeof(table), "%s", name);
  depth++;
  return LUA_TTABLE;
}

void lua_pushcclosure(lua_State *L, lua_CFunction fn, int n) {
  (void)L;
  pushed = n ? NULL : fn; /* a closure could keep the original in an upvalue */
  depth++;
}

void lua_setfield(lua_State *L, int idx, const char *k) {
  (void)L;
  (void)idx;
  if (fields < 8) {
    snprintf(field[fields], sizeof(field[0]), "%s", k);
    value[fields] = pushed;
  }
  fields++;
  pushed = NULL;
  depth--;
}

void lua_settop(lua_State *L, int idx) {
  (void)L;
  if (idx < 0)
    depth += idx + 1; /* lua_pop() */
}

void lua_pushnil(lua_State *L) {
  (void)L;
  nils++;
}

const char *lua_pushstring(lua_State *L, const char *s) {
  (void)L;
  snprintf(text, sizeof(text), "%s", s);
  return s;
}

#define SYSFUNC_TEST
#include "../../src/sysfunc.c"

/* ------------------------------------------------------------------------ */
static SFCTX ctx;

/* a server that has just been started: http_cgictx_get() zeroes the block */
static void restart(void) {
  memset(&ctx, 0, sizeof(ctx));
  memcpy(ctx.eye, SF_EYE, sizeof(ctx.eye));
  messages = 0;
  message[0] = '\0';
  locks = 0;
}

static void value_case(const char *setting, int want) {
  char msg[80];
  const char *shown = setting ? setting : "(not set)";

  restart();
  snprintf(msg, sizeof(msg), "setting %s: answer", shown);
  CHECK_EQ(sfallow(&ctx, setting), want, msg);
  snprintf(msg, sizeof(msg), "setting %s: stored", shown);
  CHECK_EQ(ctx.state, want ? SF_ENABLED : SF_DISABLED, msg);
  snprintf(msg, sizeof(msg), "setting %s: console messages", shown);
  CHECK_EQ(messages, want, msg);
}

int main(void) {
  int i;

  /* only YES enables */
  value_case("YES", 1);
  value_case(NULL, 0);
  value_case("", 0);
  value_case("NO", 0);
  value_case("yes", 0);
  value_case("Yes", 0);
  value_case("YESS", 0);
  value_case("YE", 0);
  value_case("1", 0);
  value_case("TRUE", 0);

  restart();
  sfallow(&ctx, "YES");
  CHECK(strstr(message, "HTTPD506I") != NULL, "enabled: message number");
  CHECK_EQ(locks, 1, "the value is stored under the lock");
  CHECK_EQ(locked, 0, "the lock is released");

  /* the first request decides until the server ends */
  restart();
  CHECK_EQ(sfallow(&ctx, NULL), 0, "first request: disabled");
  CHECK_EQ(sfallow(&ctx, "YES"), 0, "a later YES changes nothing");
  CHECK_EQ(messages, 0, "disabled: no console message");

  restart();
  CHECK_EQ(sfallow(&ctx, "YES"), 1, "first request: enabled");
  CHECK_EQ(sfallow(&ctx, NULL), 1, "a later request without it: enabled");
  CHECK_EQ(sfallow(&ctx, "YES"), 1, "and with it: enabled");
  CHECK_EQ(messages, 1, "one console message per server start");

  /* two first requests at once: the one that stores first wins */
  restart();
  race_state = &ctx.state;
  race_value = SF_DISABLED;
  CHECK_EQ(sfallow(&ctx, "YES"), 0, "another request stored disabled first");
  CHECK_EQ(ctx.state, SF_DISABLED, "its value stays");
  CHECK_EQ(messages, 0, "and no message for the value that lost");

  restart();
  race_state = &ctx.state;
  race_value = SF_ENABLED;
  CHECK_EQ(sfallow(&ctx, NULL), 1, "another request stored enabled first");
  CHECK_EQ(messages, 0, "the message is that request's");

  /* no block from HTTPD: nothing to keep the value in */
  restart();
  CHECK_EQ(sfallow(NULL, "YES"), 0, "no context block: disabled");
  CHECK_EQ(messages, 1, "no context block: console message");
  CHECK(strstr(message, "HTTPD507E") != NULL, "no block: message number");

  /* what a disabled server does to the os table */
  {
    static const char *const want[] = {"cmd", "herc", "storage",
                                       "execute", "wtor"};
    lua_CFunction fn;

    sfblock(NULL);
    CHECK(strcmp(table, "os") == 0, "the os library");
    CHECK_EQ(fields, 5, "five functions replaced");
    CHECK_EQ(depth, 0, "the stack is as before");
    for (i = 0; i < 5; i++) {
      CHECK(strcmp(field[i], want[i]) == 0, want[i]);
      CHECK(value[i] != NULL, "replaced by a function without upvalues");
    }

    fn = value[0];
    if (fn) {
      CHECK_EQ(fn(NULL), 2, "a disabled function returns two values");
      CHECK_EQ(nils, 1, "the first is nil");
      CHECK(strcmp(text, "disabled by the server configuration") == 0,
            "the second says why");
    }
  }

  return mbt_test_summary("TSTSYSFN");
}
