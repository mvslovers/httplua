/* DSPATH.C - which script to run, and its path in a fixed buffer */
#include <string.h>
#include "dspath.h"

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
