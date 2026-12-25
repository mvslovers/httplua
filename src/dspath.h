#ifndef DSPATH_H
#define DSPATH_H

#include <stddef.h>

/* Copy src into dst (size bytes) if it fits with its terminator.
   Returns 1 on success; 0 and dst untouched when strlen(src) >= size. */
int dscopy(char *dst, size_t size, const char *src);

/* Look up a request variable by name; NULL when it is not set. */
typedef const char *(*dsenv_t)(void *ctx, const char *name);

/* The script this request runs: the absolute UFS path the server names in
   SCRIPT_FILENAME. NULL when it names none; nothing is run then. */
const char *dsscript(dsenv_t env, void *ctx);

#endif /* DSPATH_H */
