/* SYSFUNC.C - which scripts are offered the functions that act on the whole
   system */
#include <string.h>

/* its test brings a lock() and a wtof() of its own */
#ifndef SYSFUNC_TEST
#include <mvs/lock.h>
#include <mvs/wto.h>
#endif

#include "sysfunc.h"

/* The setting is read once per server: it applies from the start of the
   server to its end. */
int sfallow(SFCTX *ctx, const char *setting) {
  int stored = 0;
  int state;

  if (!ctx) {
    wtof("HTTPD507E HTTPLUA: system functions disabled, no context block");
    return 0;
  }

  lock(&ctx->state, LOCK_EXC);
  if (ctx->state == SF_UNSET) {
    ctx->state = setting && !strcmp(setting, "YES") ? SF_ENABLED : SF_DISABLED;
    stored = 1;
  }
  state = ctx->state;
  unlock(&ctx->state, LOCK_EXC);

  if (stored && state == SF_ENABLED)
    wtof("HTTPD506I HTTPLUA: os.cmd, os.herc, os.storage, os.execute, os.wtor "
         "enabled");

  return state == SF_ENABLED;
}

static int sfrefuse(lua_State *L) {
  lua_pushnil(L);
  lua_pushliteral(L, "disabled by the server configuration");
  return 2;
}

/* The originals are not kept anywhere in L, so a script has no way back to
   them, also not through the debug library. */
void sfblock(lua_State *L) {
  static const char *const names[] = {"cmd", "herc", "storage", "execute",
                                      "wtor"};
  lua_getglobal(L, "os");
  for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
    lua_pushcfunction(L, sfrefuse);
    lua_setfield(L, -2, names[i]);
  }
  lua_pop(L, 1);
}
