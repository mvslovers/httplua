#ifndef DSPATH_H
#define DSPATH_H

#include <stddef.h>

/* Copy src into dst (size bytes) if it fits with its terminator.
   Returns 1 on success; 0 and dst untouched when strlen(src) >= size. */
int dscopy(char *dst, size_t size, const char *src);

/* Walk the ';'-separated candidate list in names (it is modified), copying
   the first candidate that fits into dst as the name to report and the first
   readable one as the result. A candidate with strlen >= size is skipped and
   never copied. Returns 1 when a readable candidate is in dst, else 0 (dst
   holds the first candidate that fits, or "" when none does). */
int dsfind(char *dst, size_t size, char *names, int (*readable)(const char *));

#endif /* DSPATH_H */
