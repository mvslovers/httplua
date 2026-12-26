/*
 * tstufsio.c - #36: io.open() and UFS.
 *
 * Drives the REAL functions liolib.c calls: src/ufsio.c is #included below,
 * on top of a small libufs that behaves like client/libufs.c where it
 * matters here: any mode not starting with "r" empties or creates the file,
 * ufs_fgetc() reads ahead into a buffer of its own, and a write can come
 * short.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include <mbtcheck.h>

/* ---- the libufs that ufsio.c sees -------------------------------------- */
#define LIBUFS_H
typedef unsigned int UINT32;
typedef int INT32;
#define UFS_PATH_MAX 256
#define UFS_EOF (-1)
#define UFSD_RC_NOREQ        4
#define UFSD_RC_BADSESS     16
#define UFSD_RC_NOFILE      28
#define UFSD_RC_NOTDIR      36
#define UFSD_RC_ISDIR       40
#define UFSD_RC_NOSPACE     44
#define UFSD_RC_NOINODES    48
#define UFSD_RC_IO          52
#define UFSD_RC_NAMETOOLONG 64
#define UFSD_RC_ROFS        68
#define UFSD_RC_EACCES      72

#define FILESZ 64   /* the "disk" is full here */
#define RAHEAD 4    /* read-ahead of ufs_fgetc() */

typedef struct {
  int exists;
  char data[FILESZ];
  int len;
} UFS;              /* one session, one file */

typedef struct {
  UFS *ufs;
  int pos;
  char rbuf[RAHEAD];
  int rpos;
  int rlen;
  int eof;
  int err;
} UFSFILE;

static UFSFILE the_file;
static int fopens;
static int fcloses;
static int last_rc;

static UFSFILE *ufs_fopen(UFS *ufs, const char *path, const char *mode) {
  (void)path;
  fopens++;
  if (mode[0] == 'r') {
    if (!ufs->exists) {
      last_rc = UFSD_RC_NOFILE;
      return NULL;
    }
  } else {
    ufs->exists = 1;
    ufs->len = 0;
  }
  memset(&the_file, 0, sizeof(the_file));
  the_file.ufs = ufs;
  return &the_file;
}

static int ufs_last_rc(const UFS *ufs) { (void)ufs; return last_rc; }
static void ufs_fclose(UFSFILE **f) { fcloses++; *f = NULL; }
static void ufs_fsync(UFSFILE *f) { (void)f; }
/* like libufs, these two take a NULL handle */
static INT32 ufs_ferror(const UFSFILE *f) { return f ? f->err : 1; }

static void ufs_clearerr(UFSFILE *f) {
  if (f) {
    f->eof = 0;
    f->err = 0;
  }
}

static INT32 ufs_fgetc(UFSFILE *f) {
  if (!f)
    return UFS_EOF;
  if (f->rpos >= f->rlen || f->rpos >= RAHEAD) {
    int n = f->ufs->len - f->pos;
    if (f->eof)
      return UFS_EOF;
    if (n > RAHEAD)
      n = RAHEAD;
    if (n <= 0) {
      f->eof = 1;
      return UFS_EOF;
    }
    memcpy(f->rbuf, f->ufs->data + f->pos, (size_t)n);
    f->pos += n;
    f->rlen = n;
    f->rpos = 0;
  }
  return (unsigned char)f->rbuf[f->rpos++];
}

static UINT32 ufs_fwrite(void *p, UINT32 size, UINT32 n, UFSFILE *f) {
  UINT32 want = size * n;
  UINT32 room = (UINT32)(FILESZ - f->ufs->len);
  if (f->err)
    return 0;
  if (want > room) {
    f->err = UFSD_RC_NOSPACE;
    want = room;
  }
  memcpy(f->ufs->data + f->ufs->len, p, want);
  f->ufs->len += (int)want;
  return want / size;
}

#include "../../src/ufsio.c"

/* ---- cases -------------------------------------------------------------- */

static void path_case(const char *name, int want) {
  char msg[80];

  snprintf(msg, sizeof(msg), "%s: %s", name,
           want ? "a UFS path" : "left to fopen()");
  CHECK_EQ(ufsio_is_path(name), want, msg);
}

static void names(void) {
  path_case("/www/data.txt", 1);
  path_case("/data", 1);
  path_case("./data", 1);
  path_case("lib/data.lua", 1);

  path_case("DD:SYSIN", 0);
  path_case("dd:sysin", 0);
  path_case("DD:SYSUT1(MEMBER12)", 0);
  path_case("HLQ.LIB(MEMBER12)", 0);
  path_case("SYS1.PARMLIB(IEASYS00)", 0);
  path_case("'HLQ.DATA.SET'", 0);
  path_case("DATA", 0);
  path_case("data.txt", 0);
  path_case("&&TEMP", 0);
  path_case("*SYSPRINT", 0);
  /* a slash does not turn these into paths */
  path_case("DD:A/B", 0);
  path_case("'A/B'", 0);
}

static void put(UFS *ufs, const char *text) {
  ufs->exists = 1;
  ufs->len = (int)strlen(text);
  memcpy(ufs->data, text, (size_t)ufs->len);
}

static int holds(const UFS *ufs, const char *text) {
  return ufs->len == (int)strlen(text) &&
         memcmp(ufs->data, text, strlen(text)) == 0;
}

static void modes(void) {
  static const char *const refused[] = {"a",  "ab", "a+", "r+",
                                        "w+", "r+b", "w+b"};
  static const char *const taken[] = {"r", "rb", "w", "wb"};
  char msg[80];
  size_t i;
  UFS ufs;
  UFSIO u;

  for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++) {
    put(&ufs, "keep");
    fopens = 0;
    snprintf(msg, sizeof(msg), "mode %s: refused", refused[i]);
    CHECK_EQ(ufsio_open(&u, &ufs, "/f", refused[i]), UFSIO_BADMODE, msg);
    snprintf(msg, sizeof(msg), "mode %s: no open, file kept", refused[i]);
    CHECK(fopens == 0 && u.fp == NULL && holds(&ufs, "keep"), msg);
  }
  for (i = 0; i < sizeof(taken) / sizeof(taken[0]); i++) {
    put(&ufs, "keep");
    snprintf(msg, sizeof(msg), "mode %s: opens", taken[i]);
    CHECK_EQ(ufsio_open(&u, &ufs, "/f", taken[i]), 0, msg);
    ufsio_close(&u);
  }
}

static void open_errors(void) {
  char longpath[300];
  char buf[32];
  UFS ufs;
  UFSIO u;

  memset(&ufs, 0, sizeof(ufs));
  CHECK_EQ(ufsio_open(&u, &ufs, "/nofile", "r"), UFSD_RC_NOFILE,
           "missing file: the server's code");
  CHECK(u.fp == NULL, "missing file: no handle");
  CHECK(!ufs.exists, "missing file: nothing created");
  CHECK(strcmp(ufsio_reason(UFSD_RC_NOFILE, buf, sizeof(buf)),
               "no such file or directory") == 0, "text for NOFILE");
  CHECK(strcmp(ufsio_reason(UFSD_RC_EACCES, buf, sizeof(buf)),
               "permission denied") == 0, "text for EACCES");
  CHECK(strcmp(ufsio_reason(99, buf, sizeof(buf)), "UFS error 99") == 0,
        "text for an unknown code");

  CHECK_EQ(ufsio_open(&u, NULL, "/f", "w"), -1, "no UFS session");

  memset(longpath, 'a', sizeof(longpath));
  longpath[0] = '/';
  longpath[256] = '\0';
  fopens = 0;
  CHECK_EQ(ufsio_open(&u, &ufs, longpath, "w"), UFSD_RC_NAMETOOLONG,
           "256 characters: too long");
  CHECK_EQ(fopens, 0, "256 characters: libufs is not called");
}

/* every format of read() goes through the same buffer */
static void reading(void) {
  char buf[64];
  UFS ufs;
  UFSIO u;
  size_t n;
  int c;

  put(&ufs, "12 abcdefgh");
  CHECK_EQ(ufsio_open(&u, &ufs, "/f", "r"), 0, "open for reading");

  c = ufsio_getc(&u);
  ufsio_ungetc(&u, c);
  CHECK_EQ(ufsio_getc(&u), '1', "given back, then read again");
  CHECK_EQ(ufsio_getc(&u), '2', "next character");
  c = ufsio_getc(&u);
  ufsio_ungetc(&u, c);
  n = ufsio_read(&u, buf, 4);
  CHECK(n == 4 && memcmp(buf, " abc", 4) == 0,
        "read(n) starts with the character given back");
  n = ufsio_read(&u, buf, sizeof(buf));
  CHECK(n == 5 && memcmp(buf, "defgh", 5) == 0,
        "the rest, nothing lost in the read-ahead buffer");
  c = ufsio_getc(&u);
  CHECK_EQ(c, UFS_EOF, "end of file");
  ufsio_ungetc(&u, c);
  CHECK_EQ(ufsio_getc(&u), UFS_EOF, "giving back the end does nothing");
  CHECK_EQ(ufsio_error(&u), 0, "the end is no error");

  CHECK(!ufsio_write(&u, "x", 1), "write to a file opened for reading");
  CHECK_EQ(ufsio_error(&u), UFSIO_NOTWRITING, "and its code");
  CHECK_EQ(ufsio_close(&u), 0, "closing a read file");
  CHECK(holds(&ufs, "12 abcdefgh"), "reading left the file as it was");
  CHECK(u.fp == NULL, "no handle after close");
}

static void writing(void) {
  char big[FILESZ];
  UFS ufs;
  UFSIO u;

  memset(&ufs, 0, sizeof(ufs));
  CHECK_EQ(ufsio_open(&u, &ufs, "/f", "w"), 0, "open for writing");
  CHECK(ufsio_write(&u, "one\n", 4), "write");
  CHECK_EQ(ufsio_getc(&u), UFS_EOF, "read from a file opened for writing");
  CHECK_EQ(ufsio_error(&u), UFSIO_NOTREADING, "and its code");
  ufsio_clear(&u);
  CHECK_EQ(ufsio_error(&u), 0, "cleared");
  CHECK(ufsio_write(&u, "two\n", 4), "write again");
  CHECK_EQ(ufsio_flush(&u), 0, "flush");
  CHECK_EQ(ufsio_close(&u), 0, "close");
  CHECK(holds(&ufs, "one\ntwo\n"), "content");

  /* a full disk: the write fails, and close still says so later */
  memset(big, 'b', sizeof(big));
  CHECK_EQ(ufsio_open(&u, &ufs, "/f", "w"), 0, "open again");
  CHECK(ufsio_write(&u, big, 60), "fits");
  CHECK(!ufsio_write(&u, big, 10), "does not fit");
  ufsio_clear(&u);
  CHECK_EQ(ufsio_error(&u), UFSD_RC_NOSPACE, "clearing keeps a failed write");
  CHECK(!ufsio_write(&u, "x", 1), "no write after a failed one");
  CHECK_EQ(ufsio_flush(&u), UFSD_RC_NOSPACE, "flush reports it");
  fcloses = 0;
  CHECK_EQ(ufsio_close(&u), UFSD_RC_NOSPACE, "close reports it");
  CHECK_EQ(fcloses, 1, "and closes the file all the same");
}

int main(void) {
  names();
  modes();
  open_errors();
  reading();
  writing();
  return mbt_test_summary("TSTUFSIO");
}
