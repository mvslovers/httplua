/*
 * tstundmp.c - #85: HTTPLUA loads Lua source only.
 *
 * Drives the REAL luaU_undump() HTTPLUA links: src/undump.c is #included
 * below. The TU brings the two functions of the Lua core it calls, and they
 * only record what reaches them. That every way of loading ends here is what
 * test/live/source-only.py checks.
 */
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <mbtcheck.h>

#include "../../src/undump.c"

static char message[256];
static int pushed;    /* messages on the stack */
static int thrown;    /* status given to luaD_throw() */
static int order;     /* messages there when it was thrown */
static int returned;  /* luaU_undump() came back */
static jmp_buf caught;

const char *lua_pushfstring(lua_State *L, const char *fmt, ...) {
  va_list ap;
  (void)L;
  va_start(ap, fmt);
  vsprintf(message, fmt, ap);
  va_end(ap);
  pushed++;
  return message;
}

void luaD_throw(lua_State *L, int status) {
  (void)L;
  thrown = status;
  order = pushed;
  longjmp(caught, 1);
}

static void undump(const char *name) {
  message[0] = 0;
  pushed = thrown = order = returned = 0;
  if (!setjmp(caught)) {
    luaU_undump(NULL, NULL, name); /* no stream: nothing is read */
    returned = 1;
  }
}

static void refused(const char *name, const char *shown) {
  char want[256];

  sprintf(want, "%s: precompiled chunk refused, only Lua source is loaded",
          shown);
  undump(name);
  CHECK(!returned, "no function comes back");
  CHECK_EQ(thrown, LUA_ERRSYNTAX, "the status of a chunk that does not load");
  CHECK_EQ(order, 1, "the message is pushed before the throw");
  CHECK(strcmp(message, want) == 0, "the message names the chunk");
}

int main(void) {
  refused("@/www/app.lua", "/www/app.lua"); /* loadfile(), the script */
  refused("=mode-b", "mode-b");             /* a name of the caller */
  refused("=(load)", "(load)");             /* load() of a function */
  refused("chunk", "chunk");                /* any other name */
  /* load(s) without a name: the name is the chunk itself */
  refused(LUA_SIGNATURE, "binary string");

  return mbt_test_summary("TSTUNDMP");
}
