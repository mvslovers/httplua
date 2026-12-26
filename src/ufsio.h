#ifndef UFSIO_H
#define UFSIO_H

/* The UFS side of the Lua io library: which names are UFS paths, and the
   operations of liolib.c on an open UFS file.  Nothing here calls the C
   library's stream functions, so a UFS handle never reaches them. */

#include <stddef.h>

#ifndef LIBUFS_H        /* the host test brings its own libufs */
#include "libufs.h"
#endif

/* results of ufsio_error() and ufsio_close() besides 0 and UFSD_RC_* */
#define UFSIO_SHORTWRITE  (-2)  /* fewer bytes written, no reason given */
#define UFSIO_NOTREADING  (-3)  /* read from a file opened for writing */
#define UFSIO_NOTWRITING  (-4)  /* write to a file opened for reading */
#define UFSIO_BADMODE     (-5)  /* a mode ufsio_mode_ok() refuses */

/* one open UFS file; all zero means "no UFS file" */
typedef struct {
  UFSFILE *fp;
  int writing;      /* opened with "w" */
  int pushed;       /* 'back' holds a character given back */
  int back;
  int werr;         /* first failed write; clearing errors keeps it */
  int rerr;         /* a refused read or write since the last clear */
} UFSIO;

/* True when a name given to io.open() and friends is a UFS path: it has a
   '/' and is neither a quoted data set name, a "DD:" name nor a "*" name.
   Every other name belongs to the C library, as before. */
int ufsio_is_path(const char *name)                     asm("UIOPATH");

/* True for the modes a UFS file can be opened with: "r" and "w", with or
   without "b".  libufs can neither append nor update: it would open "a" as
   "w" and empty the file. */
int ufsio_mode_ok(const char *mode)                     asm("UIOMODE");

/* Text for an error code; 'buf' is used for codes without a text. */
const char *ufsio_reason(int rc, char *buf, size_t size) asm("UIOWHY");

/* Open 'path'.  Returns 0, or the error code; nothing is opened then.  A
   refused mode returns UFSIO_BADMODE before libufs is called. */
int ufsio_open(UFSIO *u, UFS *ufs, const char *path,
               const char *mode)                        asm("UIOOPEN");

/* One character, or UFS_EOF at the end and on an error. */
int ufsio_getc(UFSIO *u)                                asm("UIOGETC");

/* Give back the character just read (UFS_EOF: nothing). */
void ufsio_ungetc(UFSIO *u, int c)                      asm("UIOUNGC");

/* Up to 'n' bytes into 'buf'; fewer only at the end and on an error. */
size_t ufsio_read(UFSIO *u, char *buf, size_t n)        asm("UIOREAD");

/* True when all 'n' bytes reached the server. */
int ufsio_write(UFSIO *u, const char *buf, size_t n)    asm("UIOWRITE");

/* 0, or the code of what went wrong on this handle. */
int ufsio_error(const UFSIO *u)                         asm("UIOERROR");

/* Forget a read error and the end of file before the next read. */
void ufsio_clear(UFSIO *u)                              asm("UIOCLEAR");

/* 0, or the code of a write that failed. */
int ufsio_flush(UFSIO *u)                               asm("UIOFLUSH");

/* Close; returns as ufsio_flush() does.  The handle is closed either way. */
int ufsio_close(UFSIO *u)                               asm("UIOCLOSE");

#endif /* UFSIO_H */
