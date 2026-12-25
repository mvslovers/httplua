/*
 * tstdspth.c - #22: a script path of 256 characters or more must not be copied
 * into main_lua()'s dataset[256]; the request gets the existing 404 instead.
 * And only the script the server names is run.
 *
 * This test drives the REAL functions: src/dspath.c is #included below. A guard
 * area follows the 256-byte buffer, so a write behind it is seen.
 */
#include <stdio.h>
#include <string.h>

#include <mbtcheck.h>

#include "../../src/dspath.c"

#define BUFSZ  256
#define GUARDSZ 128
#define GUARD  0x5A

struct frame {
  char buf[BUFSZ];
  char guard[GUARDSZ];
};

static void reset(struct frame *f) {
  memset(f->buf, 'X', BUFSZ);
  memset(f->guard, GUARD, GUARDSZ);
}

static int guard_intact(const struct frame *f) {
  int i;
  for (i = 0; i < GUARDSZ; i++)
    if ((unsigned char)f->guard[i] != GUARD)
      return 0;
  return 1;
}

/* "/aaaa..." of exactly len characters */
static void mkpath(char *p, size_t len) {
  p[0] = '/';
  memset(p + 1, 'a', len - 1);
  p[len] = '\0';
}

static void copy_case(size_t len, int want) {
  struct frame f;
  char src[400];
  char msg[80];

  mkpath(src, len);
  reset(&f);
  snprintf(msg, sizeof(msg), "script path %u: copy result", (unsigned)len);
  CHECK_EQ(dscopy(f.buf, sizeof(f.buf), src), want, msg);
  snprintf(msg, sizeof(msg), "script path %u: nothing written behind buffer",
           (unsigned)len);
  CHECK(guard_intact(&f), msg);
  if (want) {
    snprintf(msg, sizeof(msg), "script path %u: copied intact", (unsigned)len);
    CHECK(strcmp(f.buf, src) == 0, msg);
  } else {
    snprintf(msg, sizeof(msg), "script path %u: buffer untouched", (unsigned)len);
    CHECK(f.buf[0] == 'X' && f.buf[BUFSZ - 1] == 'X', msg);
  }
}

/* the request variables a case offers to dsscript() */
struct env {
  const char *script_filename;
  const char *request_path;
};

static const char *env_get(void *ctx, const char *name) {
  const struct env *e = ctx;

  if (strcmp(name, "SCRIPT_FILENAME") == 0)
    return e->script_filename;
  if (strcmp(name, "REQUEST_PATH") == 0)
    return e->request_path;
  return NULL;
}

static void none_case(const char *script_filename, const char *request_path) {
  struct env e;
  char msg[160];

  e.script_filename = script_filename;
  e.request_path = request_path;
  snprintf(msg, sizeof(msg), "SCRIPT_FILENAME %s, request %s: no script",
           script_filename ? script_filename : "(unset)", request_path);
  CHECK(dsscript(env_get, &e) == NULL, msg);
}

/* only the script the server names is run */
static void script_cases(void) {
  struct env e;
  const char *got;

  e.script_filename = "/www/lua/app.lua";
  e.request_path = "/lua/other.lua";
  got = dsscript(env_get, &e);
  CHECK(got != NULL && strcmp(got, "/www/lua/app.lua") == 0,
        "server names the script: that one");

  none_case(NULL, "/lua/app.lua");
  none_case(NULL, "/lua/x/app.lua");
  none_case(NULL, "/app.lua");
  none_case(NULL, "/lua/");
  none_case("", "/lua/app.lua");
  none_case("app.lua", "/lua/app.lua");
}

int main(void) {
  script_cases();

  /* SCRIPT_FILENAME: 255 fits (with the terminator), 256 and 383 do not */
  copy_case(255, 1);
  copy_case(256, 0);
  copy_case(383, 0);

  return mbt_test_summary("TSTDSPTH");
}
