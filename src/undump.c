/* undump.c -- HTTPLUA loads Lua source only (#85).

   Every way of loading a chunk -- the requested script, load(), loadfile(),
   dofile() and require() -- goes through lua_load(), and the core hands a
   chunk that starts as a precompiled one to luaU_undump().  This function
   takes the place of the one in lua370: ld370 takes a member of liblua370.a
   only for a name that is still unresolved, so lundump.o stays out of
   HTTPLUA.

   LUAU0001 and LUAD0017 are lua370's names (lundump.h and ldo.h, headers it
   does not install).  Check them when lua370 is updated: if it renames
   luaU_undump(), the link still succeeds and takes the loader of lua370
   again.  test/live/source-only.py notices that. */
#include "lua.h"

struct Zio;
struct LClosure;

/* luaD_throw() of the core: ends the load with `status` and the message on
   top of the stack */
void luaD_throw(lua_State *L, int status) asm("LUAD0017")
    __attribute__((noreturn));

struct LClosure *luaU_undump(lua_State *L, const struct Zio *Z, const char *name)
    asm("LUAU0001");

/* LUA_ERRSYNTAX through luaD_throw(), as for any chunk that does not load:
   load() returns nil and the message and calls no message handler, which
   lua_error() would do. */
struct LClosure *luaU_undump(lua_State *L, const struct Zio *Z, const char *name) {
  (void)Z; /* nothing of the chunk is read */

  /* the chunk name as lua370 shows it in its own messages */
  if (*name == '@' || *name == '=')
    name++;
  else if (*name == LUA_SIGNATURE[0])
    name = "binary string";

  lua_pushfstring(L, "%s: precompiled chunk refused, only Lua source is loaded",
                  name);
  luaD_throw(L, LUA_ERRSYNTAX);
}
