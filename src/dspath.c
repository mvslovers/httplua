/* DSPATH.C - bounded copies of script path names into a fixed buffer */
#include <string.h>
#include "dspath.h"

int dscopy(char *dst, size_t size, const char *src) {
  size_t len = strlen(src);

  if (len >= size)
    return 0;
  memcpy(dst, src, len + 1);
  return 1;
}

int dsfind(char *dst, size_t size, char *names, int (*readable)(const char *)) {
  char *name;
  char *rest;

  dst[0] = '\0';
  for (name = strtok(names, ";"); name; name = strtok(rest, ";")) {
    rest = strtok(NULL, "");
    if (strlen(name) >= size)
      continue; /* would not fit: never copied, never opened */
    if (!dst[0])
      dscopy(dst, size, name);
    if (readable(name)) {
      dscopy(dst, size, name);
      return 1;
    }
  }
  return 0;
}
