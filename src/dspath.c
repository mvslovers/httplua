/* DSPATH.C - which script to run, its path in a fixed buffer, and the status
   when it cannot be read */
#include <string.h>
#include "dspath.h"

#ifndef LIBUFS_H        /* the host test brings its own codes */
#include "libufs.h"
#endif

int dscopy(char *dst, size_t size, const char *src) {
  size_t len = strlen(src);

  if (len >= size)
    return 0;
  memcpy(dst, src, len + 1);
  return 1;
}

const char *dsscript(dsenv_t env, void *ctx) {
  const char *script = env(ctx, "SCRIPT_FILENAME");

  return (script && script[0] == '/') ? script : NULL;
}

int dsunread(int ufsrc) {
  if (ufsrc < 0)                      /* no session, or no UFSD to call */
    return 503;
  switch (ufsrc) {
  case UFSD_RC_CORRUPT:               /* UFSD is going away */
  case UFSD_RC_BADSESS:               /* UFSD was started again */
    return 503;
  default:
    return 404;
  }
}
