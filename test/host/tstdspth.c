/*
 * tstdspth.c - #22: a script path of 256 characters or more must not be copied
 * into main_lua()'s dataset[256]; the request gets the existing 404 instead.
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

static int opened;                 /* readable() calls */
static int ok_all(const char *n)   { (void)n; opened++; return 1; }
static int ok_none(const char *n)  { (void)n; opened++; return 0; }
static int ok_last(const char *n)  { opened++; return strcmp(n, "/ok") == 0; }

static void reset(struct frame *f) {
  memset(f->buf, 'X', BUFSZ);
  memset(f->guard, GUARD, GUARDSZ);
  opened = 0;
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

static void find_case(size_t len, int want) {
  struct frame f;
  char names[1000];
  char msg[80];
  char one[400];

  mkpath(one, len);
  snprintf(names, sizeof(names), "%s;/ok", one);
  reset(&f);
  /* the long candidate comes first; "/ok" is short and readable (ok_last) */
  snprintf(msg, sizeof(msg), "candidate %u then /ok: found", (unsigned)len);
  CHECK_EQ(dsfind(f.buf, sizeof(f.buf), names, ok_last), want, msg);
  snprintf(msg, sizeof(msg), "candidate %u: nothing written behind buffer",
           (unsigned)len);
  CHECK(guard_intact(&f), msg);
}

static void only_case(size_t len, int want_found) {
  struct frame f;
  char names[500];
  char msg[80];

  mkpath(names, len);
  reset(&f);
  snprintf(msg, sizeof(msg), "only candidate %u: result", (unsigned)len);
  CHECK_EQ(dsfind(f.buf, sizeof(f.buf), names, ok_all), want_found, msg);
  snprintf(msg, sizeof(msg), "only candidate %u: nothing written behind buffer",
           (unsigned)len);
  CHECK(guard_intact(&f), msg);
  snprintf(msg, sizeof(msg), "only candidate %u: readable() asked %d times",
           (unsigned)len, want_found);
  CHECK_EQ(opened, want_found, msg);
  if (!want_found) {
    snprintf(msg, sizeof(msg), "only candidate %u: name left empty",
             (unsigned)len);
    CHECK(f.buf[0] == '\0', msg);
  }
}

int main(void) {
  /* SCRIPT_FILENAME: 255 fits (with the terminator), 256 and 383 do not */
  copy_case(255, 1);
  copy_case(256, 0);
  copy_case(383, 0);

  /* a single CGILUA_PATH candidate at the same boundary */
  only_case(255, 1);
  only_case(256, 0);
  only_case(383, 0);

  /* a too long candidate is skipped, the next one still works */
  find_case(255, 1);
  find_case(256, 1);
  find_case(383, 1);

  /* nothing readable: the first fitting candidate is reported, none opened
     beyond the fitting ones */
  {
    struct frame f;
    char names[800];
    char lng[400];

    mkpath(lng, 300);
    snprintf(names, sizeof(names), "%s;/first;/second", lng);
    reset(&f);
    CHECK_EQ(dsfind(f.buf, sizeof(f.buf), names, ok_none), 0,
             "no readable candidate: not found");
    CHECK(strcmp(f.buf, "/first") == 0,
          "no readable candidate: first fitting one reported");
    CHECK_EQ(opened, 2, "no readable candidate: long one never opened");
    CHECK(guard_intact(&f), "no readable candidate: guard intact");
  }

  return mbt_test_summary("TSTDSPTH");
}
