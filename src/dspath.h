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

/* The status for a script that could not be read, from ufs_last_rc() after
   the UFS open (-1 without a session): 404 when the file system answered, 503
   when it was not available and the script was never looked up. */
int dsunread(int ufsrc);

#endif /* DSPATH_H */
