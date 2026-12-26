/* UFSIO.C - the UFS side of the Lua io library (#36) */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "ufsio.h"

int ufsio_is_path(const char *name)
{
  if (!strchr(name, '/'))
    return 0;
  if (name[0] == '\'' || name[0] == '*')
    return 0;
  if (tolower((unsigned char)name[0]) == 'd' &&
      tolower((unsigned char)name[1]) == 'd' && name[2] == ':')
    return 0;
  return 1;
}

int ufsio_mode_ok(const char *mode)
{
  if (mode[0] != 'r' && mode[0] != 'w')
    return 0;
  return strspn(mode + 1, "b") == strlen(mode + 1);
}

const char *ufsio_reason(int rc, char *buf, size_t size)
{
  switch (rc) {
  case -1:                    return "UFSD is not available";
  case UFSIO_SHORTWRITE:      return "not all data was written";
  case UFSIO_NOTREADING:      return "file is not open for reading";
  case UFSIO_NOTWRITING:      return "file is not open for writing";
  case UFSIO_BADMODE:         return "mode is not supported for UFS files";
  case UFSD_RC_NOREQ:         return "UFSD has no free request block or file";
  case UFSD_RC_BADSESS:       return "UFS session is no longer valid";
  case UFSD_RC_NOFILE:        return "no such file or directory";
  case UFSD_RC_NOTDIR:        return "not a directory";
  case UFSD_RC_ISDIR:         return "is a directory";
  case UFSD_RC_NOSPACE:       return "no space left on the file system";
  case UFSD_RC_NOINODES:      return "no free inodes";
  case UFSD_RC_IO:            return "I/O error";
  case UFSD_RC_NAMETOOLONG:   return "file name too long";
  case UFSD_RC_ROFS:          return "read-only file system";
  case UFSD_RC_EACCES:        return "permission denied";
  default:
    snprintf(buf, size, "UFS error %d", rc);
    return buf;
  }
}

int ufsio_open(UFSIO *u, UFS *ufs, const char *path, const char *mode)
{
  int rc;

  memset(u, 0, sizeof(*u));
  /* libufs would open these modes as "w" and empty the file */
  if (!ufsio_mode_ok(mode))
    return UFSIO_BADMODE;
  if (!ufs)
    return -1;
  /* libufs refuses a longer path without setting a reason */
  if (strlen(path) >= UFS_PATH_MAX)
    return UFSD_RC_NAMETOOLONG;

  u->fp = ufs_fopen(ufs, path, mode);
  if (!u->fp) {
    rc = ufs_last_rc(ufs);
    return rc ? rc : UFSD_RC_IO;
  }
  u->writing = (mode[0] == 'w');
  return 0;
}

int ufsio_getc(UFSIO *u)
{
  if (u->writing) {
    u->rerr = UFSIO_NOTREADING;
    return UFS_EOF;
  }
  if (u->pushed) {
    u->pushed = 0;
    return u->back;
  }
  /* ufs_fgetc() alone: ufs_fread() would pass by its read-ahead buffer */
  return ufs_fgetc(u->fp);
}

void ufsio_ungetc(UFSIO *u, int c)
{
  if (c == UFS_EOF)
    return;
  u->pushed = 1;
  u->back = c;
}

size_t ufsio_read(UFSIO *u, char *buf, size_t n)
{
  size_t done;
  int c;

  for (done = 0; done < n; done++) {
    c = ufsio_getc(u);
    if (c == UFS_EOF)
      break;
    buf[done] = (char)c;
  }
  return done;
}

int ufsio_write(UFSIO *u, const char *buf, size_t n)
{
  int rc;

  if (!u->writing) {
    u->rerr = UFSIO_NOTWRITING;
    return 0;
  }
  if (u->werr)
    return 0;
  /* ufs_fwrite() only reads the buffer, its prototype lacks the const */
  if (ufs_fwrite((void *)(size_t)buf, 1, (UINT32)n, u->fp) != (UINT32)n) {
    rc = ufs_ferror(u->fp);
    u->werr = rc ? rc : UFSIO_SHORTWRITE;
    return 0;
  }
  return 1;
}

int ufsio_error(const UFSIO *u)
{
  if (u->rerr)
    return u->rerr;
  if (u->werr)
    return u->werr;
  return ufs_ferror(u->fp);
}

void ufsio_clear(UFSIO *u)
{
  u->rerr = 0;
  ufs_clearerr(u->fp);
}

int ufsio_flush(UFSIO *u)
{
  if (!u->writing)
    return 0;
  ufs_fsync(u->fp);             /* returns nothing: ask afterwards */
  if (u->werr)
    return u->werr;
  return ufs_ferror(u->fp);
}

int ufsio_close(UFSIO *u)
{
  int rc = ufsio_flush(u);

  ufs_fclose(&u->fp);
  memset(u, 0, sizeof(*u));
  return rc;
}
