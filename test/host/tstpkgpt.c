/*
 * tstpkgpt.c - #89: the default search path of require() is the same in every
 * installation.
 *
 * Drives the REAL luaopen_package() HTTPLUA links: src/loadlib.c is #included
 * below. The server this TU makes up runs under a user ID and has a TSO
 * prefix, and neither of them may show up in package.path or package.cpath.
 * The TU brings the few functions of Lua that luaopen_package() calls; they
 * keep a string only until it is stored in the table. The MVS headers
 * loadlib.c includes are empty files in test/host/stub.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mbtcheck.h>

#define LUA_LIB /* loadlib.c sets it; luaconf.h is read before it here */

#include "lua.h"
#include "lauxlib.h"

/* ---- the MVS control blocks: a user ID and a TSO prefix ----------------- */
struct fake_upt {
  char dontcare[16];
  char uptprefx[7];
  char uptprefl;
};
struct fake_pscb {
  char dontcare[52];
  struct fake_upt *pscbupt;
  short pscbuptl;
};

static struct fake_upt upt = {{0}, {'P', 'R', 'E', 'F'}, 4};
static struct fake_pscb pscb = {{0}, &upt, sizeof(struct fake_upt)};

typedef struct {
  void *ppapscb;
} CLIBPPA;

typedef struct {
  char aceeuser[9]; /* length, then the name padded with blanks */
} ACEE;

typedef struct {
  void *crtufs;
} CLIBCRT;

static CLIBPPA ppa = {&pscb};
static ACEE acee = {{4, 'U', 'S', 'E', 'R', ' ', ' ', ' ', ' '}};

/* not every build of loadlib.c asks for all of these */
__attribute__((unused)) static CLIBPPA *__ppaget(void) { return &ppa; }
__attribute__((unused)) static ACEE *racf_get_acee(void) { return &acee; }
static CLIBCRT *__crtget(void) { return NULL; }

/* ---- the libufs that loadlib.c sees ------------------------------------- */
#define LIBUFS_H
#define HTTPCGI_H
typedef struct ufs UFS;
typedef struct ufsfile UFSFILE;

static UFSFILE *ufs_fopen(UFS *ufs, const char *path, const char *mode) {
  (void)ufs;
  (void)path;
  (void)mode;
  return NULL;
}

static void ufs_fclose(UFSFILE **fp) { (void)fp; }

/* ---- the Lua API luaopen_package() sees --------------------------------- */
static char top[512];   /* the string pushed last */
static char pkg_path[512];  /* package.path ... */
static char pkg_cpath[512]; /* ... and package.cpath, as stored */
static char userdata[2][512];
static int userdatas;

static void keep(char *to, const char *from) {
  snprintf(to, sizeof(pkg_path), "%s", from);
}

void *lua_newuserdatauv(lua_State *L, size_t size, int n) {
  (void)L;
  (void)n;
  if (userdatas >= 2 || size > sizeof(userdata[0]))
    abort();
  return userdata[userdatas++];
}

const char *lua_pushstring(lua_State *L, const char *s) {
  (void)L;
  keep(top, s);
  return s;
}

/* only setpath() calls it: the name of the versioned environment variable */
const char *lua_pushfstring(lua_State *L, const char *fmt, ...) {
  static char name[32];
  va_list ap;
  const char *first, *second;
  (void)L;
  va_start(ap, fmt);
  first = va_arg(ap, const char *);
  second = va_arg(ap, const char *);
  va_end(ap);
  snprintf(name, sizeof(name), "%s%s", first, second);
  return name;
}

void lua_setfield(lua_State *L, int idx, const char *k) {
  (void)L;
  (void)idx;
  if (strcmp(k, "path") == 0)
    keep(pkg_path, top);
  else if (strcmp(k, "cpath") == 0)
    keep(pkg_cpath, top);
}

void luaL_buffinit(lua_State *L, luaL_Buffer *B) {
  (void)L;
  B->b = B->init.b;
  B->size = sizeof(B->init.b);
  B->n = 0;
}

char *luaL_prepbuffsize(luaL_Buffer *B, size_t sz) {
  if (B->n + sz > B->size)
    abort();
  return B->b + B->n;
}

void luaL_addlstring(luaL_Buffer *B, const char *s, size_t l) {
  memcpy(luaL_prepbuffsize(B, l), s, l);
  B->n += l;
}

void luaL_addstring(luaL_Buffer *B, const char *s) {
  luaL_addlstring(B, s, strlen(s));
}

void luaL_pushresult(luaL_Buffer *B) {
  snprintf(top, sizeof(top), "%.*s", (int)B->n, B->b);
}

int lua_getfield(lua_State *L, int idx, const char *k) {
  (void)L;
  (void)idx;
  (void)k;
  return LUA_TNIL; /* no LUA_NOENV */
}

int lua_toboolean(lua_State *L, int idx) {
  (void)L;
  (void)idx;
  return 0;
}

/* the rest of luaopen_package() builds tables: nothing to see here */
int luaL_getsubtable(lua_State *L, int idx, const char *fname) {
  (void)L;
  (void)idx;
  (void)fname;
  return 0;
}
void luaL_checkversion_(lua_State *L, lua_Number ver, size_t sz) {
  (void)L;
  (void)ver;
  (void)sz;
}
void luaL_setfuncs(lua_State *L, const luaL_Reg *l, int nup) {
  (void)L;
  (void)l;
  (void)nup;
}
void lua_createtable(lua_State *L, int narr, int nrec) {
  (void)L;
  (void)narr;
  (void)nrec;
}
void lua_pushcclosure(lua_State *L, lua_CFunction fn, int n) {
  (void)L;
  (void)fn;
  (void)n;
}
int lua_setmetatable(lua_State *L, int idx) {
  (void)L;
  (void)idx;
  return 1;
}
void lua_pushvalue(lua_State *L, int idx) {
  (void)L;
  (void)idx;
}
void lua_rawseti(lua_State *L, int idx, lua_Integer n) {
  (void)L;
  (void)idx;
  (void)n;
}
int lua_rawgeti(lua_State *L, int idx, lua_Integer n) {
  (void)L;
  (void)idx;
  (void)n;
  return LUA_TTABLE;
}
void lua_settop(lua_State *L, int idx) {
  (void)L;
  (void)idx;
}

/* what only require() and package.loadlib() call: never reached */
void lua_rotate(lua_State *L, int idx, int n) {
  (void)L;
  (void)idx;
  (void)n;
  abort();
}
void lua_copy(lua_State *L, int fromidx, int toidx) {
  (void)L;
  (void)fromidx;
  (void)toidx;
  abort();
}
int lua_isstring(lua_State *L, int idx) {
  (void)L;
  (void)idx;
  abort();
}
int lua_type(lua_State *L, int idx) {
  (void)L;
  (void)idx;
  abort();
}
const char *lua_tolstring(lua_State *L, int idx, size_t *len) {
  (void)L;
  (void)idx;
  (void)len;
  abort();
}
void *lua_touserdata(lua_State *L, int idx) {
  (void)L;
  (void)idx;
  abort();
}
void lua_pushnil(lua_State *L) {
  (void)L;
  abort();
}
const char *lua_pushlstring(lua_State *L, const char *s, size_t len) {
  (void)L;
  (void)s;
  (void)len;
  abort();
}
void lua_pushboolean(lua_State *L, int b) {
  (void)L;
  (void)b;
  abort();
}
void lua_pushlightuserdata(lua_State *L, void *p) {
  (void)L;
  (void)p;
  abort();
}
void lua_callk(lua_State *L, int nargs, int nresults, lua_KContext ctx, lua_KFunction k) {
  (void)L;
  (void)nargs;
  (void)nresults;
  (void)ctx;
  (void)k;
  abort();
}
const char *luaL_checklstring(lua_State *L, int arg, size_t *l) {
  (void)L;
  (void)arg;
  (void)l;
  abort();
}
const char *luaL_optlstring(lua_State *L, int arg, const char *def, size_t *l) {
  (void)L;
  (void)arg;
  (void)def;
  (void)l;
  abort();
}
int luaL_error(lua_State *L, const char *fmt, ...) {
  (void)L;
  (void)fmt;
  abort();
}
int luaL_loadfilex(lua_State *L, const char *filename, const char *mode) {
  (void)L;
  (void)filename;
  (void)mode;
  abort();
}
lua_Integer luaL_len(lua_State *L, int idx) {
  (void)L;
  (void)idx;
  abort();
}
void luaL_addgsub(luaL_Buffer *b, const char *s, const char *p, const char *r) {
  (void)b;
  (void)s;
  (void)p;
  (void)r;
  abort();
}
const char *luaL_gsub(lua_State *L, const char *s, const char *p, const char *r) {
  (void)L;
  (void)s;
  (void)p;
  (void)r;
  abort();
}
void luaL_addvalue(luaL_Buffer *B) {
  (void)B;
  abort();
}

#include "../../src/loadlib.c"

/* ------------------------------------------------------------------------ */
#define PATH_DFT "LUA370.LUA(?);LUA370.LOCAL.LUA(?);LUA370.SHARE.LUA(?)"
#define CPATH_DFT                                                             \
  "LUA370.LINKLIB(?);LUA370.LOCAL.LINKLIB(?);LUA370.SHARE.LINKLIB(?)"

/* what a request gets, with LUA_PATH and LUA_CPATH set to the two values */
static void open_package(const char *lua_path, const char *lua_cpath) {
  unsetenv("LUA_PATH" LUA_VERSUFFIX);
  unsetenv("LUA_CPATH" LUA_VERSUFFIX);
  unsetenv("LUA_PATH");
  unsetenv("LUA_CPATH");
  if (lua_path)
    setenv("LUA_PATH", lua_path, 1);
  if (lua_cpath)
    setenv("LUA_CPATH", lua_cpath, 1);
  userdatas = 0;
  pkg_path[0] = 0;
  pkg_cpath[0] = 0;
  luaopen_package(NULL);
}

static void is(const char *got, const char *want, const char *what) {
  if (strcmp(got, want) != 0)
    printf("%s: %s\n", what, got);
  CHECK(strcmp(got, want) == 0, what);
}

int main(void) {
  open_package(NULL, NULL);
  is(pkg_path, PATH_DFT, "package.path is the default");
  is(pkg_cpath, CPATH_DFT, "package.cpath is the default");

  /* ";;" stands for the default list */
  open_package(";;", ";;");
  is(pkg_path, PATH_DFT, "LUA_PATH ;;");
  is(pkg_cpath, CPATH_DFT, "LUA_CPATH ;;");

  open_package("A.LUA(?);;B.LUA(?)", "A.LINKLIB(?);;B.LINKLIB(?)");
  is(pkg_path, "A.LUA(?);" PATH_DFT ";B.LUA(?)", "LUA_PATH around ;;");
  is(pkg_cpath, "A.LINKLIB(?);" CPATH_DFT ";B.LINKLIB(?)", "LUA_CPATH around ;;");

  /* a path without ";;" is the whole list */
  open_package("A.LUA(?)", "A.LINKLIB(?)");
  is(pkg_path, "A.LUA(?)", "LUA_PATH alone");
  is(pkg_cpath, "A.LINKLIB(?)", "LUA_CPATH alone");

  return mbt_test_summary("TSTPKGPT");
}
