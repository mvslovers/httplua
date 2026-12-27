/* os.cmd, os.herc, os.storage, os.execute and os.wtor act on the system as a
   whole.  A script gets them only where the server configuration says so. */
#ifndef SYSFUNC_H
#define SYSFUNC_H

#include "lua.h"

/* the line of the SYSENV (or ENVIRON) DD that enables them, value YES */
#define SF_SETTING "CGILUA_SYSFUNCS"

/* eyecatcher of the block HTTPD keeps for HTTPLUA until the server ends */
#define SF_EYE "LUASYSFN"

#define SF_UNSET    0 /* a new block: HTTPD clears it */
#define SF_DISABLED 1
#define SF_ENABLED  2

typedef struct {
  char eye[8]; /* set by http_cgictx_get() */
  int state;   /* SF_UNSET until the first request has stored the setting */
} SFCTX;

/* 1 when scripts get the functions.  The first call stores what `setting`
   says (NULL when it is not set) in ctx, and every later call answers from
   there, whatever its own setting is.  0 without a ctx. */
int sfallow(SFCTX *ctx, const char *setting);

/* Replaces the five functions in the "os" table of L by one that returns nil
   and a message.  Call it after the libraries are opened and before any
   script runs. */
void sfblock(lua_State *L);

#endif /* SYSFUNC_H */
