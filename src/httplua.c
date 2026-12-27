/* HTTPLUA.C - CGI Program, REST style CGI program to execute lua scripts */
#include <ext/array.h>
#include <mvs/crt.h>
#include <mvs/env.h>
#include <mvs/wto.h>
#include <mvs/thread.h>
#include <mvs/link.h>
#include <mvs/recovery.h>
#include <mvs/storage.h>
#include <mvs/xmem.h>
#include <ext/strutil.h>
#include "libufs.h"
#include "dspath.h"
#include "tmpdsn.h"
#include "sysfunc.h"
#include "httpcgi.h"
#include <mvs/dynalloc.h>
#include <buildstamp.h>
#include <errno.h>
#include <setjmp.h>

/* lua370 headers — linked directly, no HTTPLUAX vector */
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

extern HTTPD *cgihttpd(void);
extern HTTPC *cgihttpc(void);

/* the CGI entry (__start) calls main(), which is defined further down */
int main(int argc, char **argv);

/* libc370 routines that currently lack a usable MVS prototype: loadenv/tzset/
   __exit have no public header, and mvssupa.h declares __svc99 only under
   #ifdef MUSIC. These ought to live in libc370's headers (time.h / clibenv.h /
   clibcrt.h / mvssupa.h). */
extern int  loadenv(const char *ddname);
extern void tzset(void);
extern void __exit(int rc);
extern int  __svc99(void *rb);

#define httpx http_get_httpx(httpd)

static int alloc_dummy(char *ddname);
static int alloc_temp(char *ddname, int stream);
static void alloc_failed(const char *purpose, const RB99 *rb99);
static int free_alloc(const char *ddname);

/* one call of main() under try() */
typedef struct {
  int argc;
  char **argv;
  int rc;       /* what main() returned */
  int entered;  /* set when main() is about to be called ... */
  int returned; /* ... and when it came back */
} CGIRUN;

/* os.exit() in a script ends the script, not the request: see script_exit() */
typedef struct {
  jmp_buf env;        /* back into run_script() */
  int armed;          /* run_script() is on the stack */
  int called;         /* the script ended by os.exit() */
  lua_Integer status; /* 0: successfully */
} SCRIPTEXIT;

static void run_main(CGIRUN *run);
static void close_files(void);
static void abend_again(unsigned code);
static int process_stdout(HTTPD *httpd, HTTPC *httpc, const char *script);
static int process_stderr(HTTPD *httpd, HTTPC *httpc, const char *script);
static int process_print(HTTPD *httpd, HTTPC *httpc, const char *buf);
static int main_lua(HTTPD *httpd, HTTPC *httpc, const char *script);
static const char *server_env(void *ctx, const char *name);
static void no_script(HTTPC *httpc);
static void no_ufs(HTTPC *httpc);
static void not_started(HTTPC *httpc);
static void output_incomplete(HTTPC *httpc);
static void report_output(const char *stream, const char *failed, int err,
                          const char *dsn, const char *script);
static int close_output(FILE **fp, const char *stream, const char *script);
static void no_state(HTTPC *httpc, const char *script, const char *why);
static int open_state(lua_State *L);
static SFCTX *sysfunc_ctx(HTTPD *httpd);
static int load_script(lua_State *L);
static int run_script(lua_State *L);
static int script_exit(lua_State *L);
static int script_exited(lua_State *L, HTTPC *httpc, const char *script,
                         lua_Integer status, int *answered);
static int script_failed(lua_State *L, HTTPC *httpc, const char *script);
static int answer_failed(HTTPC *httpc);
static void dumpstack(lua_State *L, const char *funcname);
static int setLuaPath(lua_State *L, const char *path);
static int setLuaCPath(lua_State *L, const char *path);

static int open_http(lua_State *L);

static int http_lua_publish(lua_State *L);

#define MAXPARMS 50 /* maximum number of arguments we can handle */

/* we want the internal label for __start as "cgistart" for use with dumps */
int __start(char *p, char *pgmname, int tsojbid, void **pgmr1) {
  CLIBGRT *grt = __grtget();
  HTTPD *httpd = NULL;
  HTTPC *httpc = NULL;
  /* a ddname follows "DD:" only once it is allocated */
  char ddstdin[12] = "DD:";
  char ddstdout[12] = "DD:";
  char ddstderr[12] = "DD:";
  int x;
  int argc;
  unsigned u;
  char *argv[MAXPARMS + 1];
  int rc;
  int parmLen;
  int progLen = 0;
  char parmbuf[310];
  unsigned char cgisp = 0;  /* heap subpool for main(), 0 = none */
  unsigned char prevsp = 0; /* ... the one it replaces */
  CGIRUN run = {0, NULL, 0, 0, 0};
  unsigned abcode = 0;
  int abended = 0;

  (void)tsojbid; /* part of the CGI calling convention, unused here */

  /* we're going to process the callers parameter list first so we
     can decide is we'll bypass the opens for the permanent datasets.
  */
  if (pgmr1) {
    /* save the program parameter list values (max 10 pointers)
       note: the first pointer is always the raw EXEC PGM=...,PARM
       or CPPL (TSO) address.
    */
    for (x = 0; x < 10; x++) {
      u = (unsigned)pgmr1[x];
      /* add to array of pointers from caller */
      arrayadd(&grt->grtptrs, (void *)(u & 0x7FFFFFFF));

      if (u) {
        if (strcmp((void *)u, HTTPD_EYE) == 0) {
          /* this is a HTTPD pointer */
          httpd = (HTTPD *)(u & 0x7FFFFFFF);
          grt->grtapp1 = httpd;
        }
        if (strcmp((void *)u, HTTPC_EYE) == 0) {
          /* this is a HTTPC pointer */
          httpc = (HTTPC *)(u & 0x7FFFFFFF);
          grt->grtapp2 = httpc;
        }
      }

      if (u & 0x80000000)
        break; /* end of VL style address list */
    }
  }

  /* if we got a HTTPC and we didn't get a HTTPD,
     then use the HTTPD from the HTTPC handle */
  if (httpc && !httpd) {
    httpd = httpc->httpd;
    grt->grtapp1 = httpd;
  }

  /* need to know if this is a TSO environment straight away
     because it determines how the permanent files will be
     opened */
  parmLen = ((unsigned int)p[0] << 8) | (unsigned int)p[1];
  if ((parmLen > 0) && (p[2] == 0)) {
    grt->grtflag1 |= GRTFLAG1_TSO;
    progLen = (unsigned int)p[3];
  }

  rc = alloc_dummy(&ddstdin[3]);
  // wtof("%s: stdin %s", __func__, ddstdin);
  if (rc) {
    not_started(httpc);
    goto quit;
  }

  rc = alloc_temp(&ddstdout[3], TMPDSN_STDOUT);
  // wtof("%s: stdout %s", __func__, ddstdout);
  if (rc) {
    not_started(httpc);
    goto quit;
  }

  rc = alloc_temp(&ddstderr[3], TMPDSN_STDERR);
  // wtof("%s: stderr %s", __func__, ddstderr);
  if (rc) {
    not_started(httpc);
    goto quit;
  }

  stdout = fopen(ddstdout, "w");
  // wtof("%s: stdout 0x%08X", __func__, stdout);
  if (!stdout) {
    wtof("Unable to open STDOUT %s", ddstdout);
    rc = 8;
    not_started(httpc);
    goto quit;
  }

  stderr = fopen(ddstderr, "w");
  // wtof("%s: stderr 0x%08X", __func__, stderr);
  if (!stderr) {
    wtof("Unable to open STDERR %s", ddstderr);
    rc = 8;
    not_started(httpc);
    goto quit;
  }

  stdin = fopen(ddstdin, "r");
  // wtof("%s: stdin 0x%08X", __func__, stdin);
  if (!stdin) {
    stdin = fopen("'NULLFILE'", "r");
    // wtof("%s: stdin 0x%08X", __func__, stdin);
  }
  if (!stdin) {
    wtof("Unable to open STDIN %s", ddstdin);
    rc = 8;
    not_started(httpc);
    goto quit;
  }

  if (loadenv("dd:SYSENV")) {
    /* no SYSENV DD, try ENVIRON DD */
    loadenv("dd:ENVIRON");
  }

  /* initialize time zone offset for this thread */
  tzset();

  if (parmLen >= (int)(sizeof(parmbuf) - 2)) {
    parmLen = sizeof(parmbuf) - 1 - 2;
  }
  if (parmLen < 0)
    parmLen = 0;

  /* We copy the parameter into our own area because
     the caller hasn't necessarily allocated room for
     a terminating NUL, nor is it necessarily correct
     to clobber the caller's area with NULs. */
  memset(parmbuf, 0, sizeof(parmbuf));
  if (grt->grtflag1 & GRTFLAG1_TSO) {
    parmLen -= 4;
    memcpy(parmbuf, p + 4, parmLen);
  } else {
    memcpy(parmbuf, p + 2, parmLen);
  }
  p = parmbuf;

  if (grt->grtflag1 & GRTFLAG1_TSO) {
    argv[0] = p;
    for (x = 0; x <= progLen; x++) {
      if (argv[0][x] == ' ') {
        argv[0][x] = 0;
        break;
      }
    }
    p += progLen;
  } else { /* batch or tso "call" */
    argv[0] = pgmname;
    pgmname[8] = '\0';
    pgmname = strchr(pgmname, ' ');
    if (pgmname)
      *pgmname = '\0';
  }

  while (*p == ' ')
    p++;

  x = 1;
  if (*p) {
    while (x < MAXPARMS) {
      char srch = ' ';

      if (*p == '"') {
        p++;
        srch = '"';
      }
      argv[x++] = p;
      p = strchr(p, srch);
      if (!p)
        break;

      *p = '\0';
      p++;
      /* skip trailing blanks */
      while (*p == ' ')
        p++;
      if (*p == '\0')
        break;
    }
  }
  argv[x] = NULL;
  argc = x;

  /* What main() allocates belongs to this request: when we abend, HTTPD frees
     the whole subpool.  Set around main() only -- the three streams above stay
     in subpool 0, because their DCBs do and are still open at that point.  An
     HTTPD without this service has 0 in the slot, and nothing is changed. */
  if (httpc && httpx && httpx->http_cgi_subpool)
    cgisp = http_cgi_subpool(httpc);
  if (cgisp)
    prevsp = __setsp(cgisp);

  run.argc = argc;
  run.argv = argv;
  abcode = try(run_main, &run);
  if (!run.entered) /* no ESTAE to be had: run it without */
    run.rc = main(argc, argv);

  if (cgisp)
    __setsp(prevsp);

  rc = run.rc;
  if (run.entered && !run.returned) {
    /* Close what is still open here, with the runtime that opened it.  HTTPD's
       may be a newer libc370, whose CLOSE frees more than an older OPEN
       obtained (SA0A). */
    abended = 1;
    close_files();
  }

quit:
  if (stdin) {
    // wtof("%s: fclose(stdin)", __func__);
    fclose(stdin);
  }
  if (stdout) {
    // wtof("%s: fclose(stdout)", __func__);
    fclose(stdout);
  }
  if (stderr) {
    // wtof("%s: fclose(stderr)", __func__);
    fclose(stderr);
  }

  /* release the allocations there are */
  if (ddstdin[3])
    free_alloc(&ddstdin[3]);
  if (ddstdout[3])
    free_alloc(&ddstdout[3]);
  if (ddstderr[3])
    free_alloc(&ddstderr[3]);

  if (abended)
    abend_again(abcode);

  __exit(rc);
  return (rc);
}

/* try() gives back the abend code, not what main() returned */
static void run_main(CGIRUN *run) {
  run->entered = 1;
  /* reports where an abend happened, then percolates it to try() */
  abendrpt(ESTAE_CREATE, DUMP_DEFAULT);
  run->rc = main(run->argc, run->argv);
  abendrpt(ESTAE_DELETE, DUMP_DEFAULT);
  run->returned = 1;
}

/* after an abend: the streams of __start and whatever the script left open */
static void close_files(void) {
  CLIBGRT *grt = __grtget();
  unsigned n;

  /* backwards: fclose() takes the entry out of the array */
  for (n = arraycount(&grt->grtfile); n > 0; n--) {
    FILE *fp = grt->grtfile[n - 1];

    /* an abend here must not replace the one we are handling */
    if (fp)
      try(fclose, fp);
  }
  stdin = NULL;
  stdout = NULL;
  stderr = NULL;
}

/* HTTPD answers, reports and frees the request's subpool as for any abend.
   code is 0x00sssuuu as try() returns it, the form SVC 13 takes. */
static void abend_again(unsigned code) {
  __asm__("LR\t1,%0\n\t"
          "SVC\t13"
          : : "r"(code | 0x80000000) /* with a dump, if there is a DD */
          : "1");
}

int main(int argc, char **argv) {
  int rc = 0;
  CLIBGRT *grt = __grtget();
  CLIBCRT *crt = __crtget();
  UFS *ufs = NULL;
  void *crtapp1 = NULL;
  void *crtapp2 = NULL;
  HTTPD *httpd = grt->grtapp1;
  HTTPC *httpc = grt->grtapp2;
  const char *script = NULL;

  (void)argc;

  if (!httpd) {
    wtof("This program %s must be called by the HTTPD web server%s", argv[0],
         "");
    /* TSO callers might not see a WTO message, so we send a STDOUT message too
     */
    printf("This program %s must be called by the HTTPD web server%s", argv[0],
           "\n");
    return 12;
  }

  /* save for our exit/external programs */
  if (crt) {
    crtapp1 = crt->crtapp1;
    crtapp2 = crt->crtapp2;
    ufs = crt->crtufs;
    crt->crtapp1 = httpd;
    crt->crtapp2 = httpc;
    /* initialize UFS session (lazy init via HTTPD) */
    crt->crtufs = http_get_ufs(httpc);
  }

  // wtof("%s: enter", argv[0]);

  // wtof("%s: ppa=0x%08X grt=0x%08X httpd=0x%08X httpc=0x%08X",
  // 	argv[0], ppa, grt, httpd, httpc);

  /* SCRIPT_FILENAME is set by HTTPD for extension-based CGI routing
     (e.g. MOD=HTTPLUA *.lua) and holds the full UFS path.  It is the only
     source of the script to run. */
  script = dsscript(server_env, httpc);
  if (script)
    rc = main_lua(httpd, httpc, script);
  else
    no_script(httpc);

  if (crt) {
    /* restore crt values */
    crt->crtapp1 = crtapp1;
    crt->crtapp2 = crtapp2;
    crt->crtufs = ufs;
  }

  // wtof("%s: exit rc=%d", argv[0], rc);
  return rc;
}

static const char *server_env(void *ctx, const char *name) {
  HTTPC *httpc = ctx;
  HTTPD *httpd = httpc->httpd; /* the http_*() macros go through it */

  return (const char *)http_get_env(httpc, name);
}

static void no_script(HTTPC *httpc) {
  HTTPD *httpd = httpc->httpd;

  wtof("HTTPD404E HTTPLUA: the server named no script for this request");
  http_resp(httpc, 404);
  http_printf(httpc, "Content-Type: text/plain\r\n");
  http_printf(httpc, "\r\n");
  http_printf(httpc, "HTTPLUA: script not found.\r\n"
              "Configure in Parmlib: "
              "MOD=HTTPLUA *.lua\r\n");
  httpc->state = CSTATE_DONE;
}

/* 0 when the script can be read, else the status that answers the request */
static int readable(const char *filename) {
  CLIBCRT *crt = __crtget();
  UFS *ufs = crt ? crt->crtufs : NULL;
  UFSFILE *ufp = NULL;
  FILE *f = NULL;
  int ufsrc = -1;

  // wtof("httplua.c:%s: enter \"%s\"", __func__, filename);

  if (ufs) {
    ufp = ufs_fopen(ufs, filename, "r");
    // wtof("httplua.c:%s: ufp=%p", __func__, ufp);
    if (ufp) {
      /* this filename exist and is readable */
      ufs_fclose(&ufp);
      return 0;
    }
    ufsrc = ufs_last_rc(ufs);
  }

  /* try opening as a dataset */
  f = fopen(filename, "r"); /* try to open file */
  // wtof("httplua.c:%s: f=%p", __func__, f);
  if (f) {
    fclose(f);
    return 0;
  }

  return dsunread(ufsrc);
}

/* the answer HTTPD itself gives for a file in this state */
static void no_ufs(HTTPC *httpc) {
  HTTPD *httpd = httpc->httpd;

  http_resp(httpc, 503);
  http_printf(httpc, "Cache-Control: no-store\r\n");
  http_printf(httpc, "Content-Type: text/plain\r\n");
  http_printf(httpc, "\r\n");
  http_printf(httpc, "503 file system not available: "
              "UFSD not reachable or a different level\n");
}

/* The request cannot get its STDIN, STDOUT or STDERR: the script is not run.
   The console says why, the client only that it was not.  Called outside
   HTTPD there is no client to answer. */
static void not_started(HTTPC *httpc) {
  HTTPD *httpd;

  if (!httpc || httpc->resp)
    return;
  httpd = httpc->httpd; /* the http_*() macros go through it */

  http_resp(httpc, 500);
  http_printf(httpc, "Content-Type: text/plain\r\n");
  http_printf(httpc, "\r\n");
  http_printf(httpc, "500 script not started\n");
  httpc->state = CSTATE_DONE;
}

/* What the script printed did not all get into STDOUT, or cannot be read back:
   send none of it.  A script that used http.print() has its status already. */
static void output_incomplete(HTTPC *httpc) {
  HTTPD *httpd = httpc->httpd;

  if (httpc->resp)
    return;

  http_resp(httpc, 500);
  http_printf(httpc, "Content-Type: text/plain\r\n");
  http_printf(httpc, "\r\n");
  http_printf(httpc, "500 script output incomplete\n");
  /* a __gc of the script cannot append to it at lua_close() */
  httpc->state = CSTATE_DONE;
}

static void report_output(const char *stream, const char *failed, int err,
                          const char *dsn, const char *script) {
  /* two lines: a console line is too short for a data set and a path */
  wtof("HTTPD505E HTTPLUA: %s incomplete, %s failed, errno=%d, DSN=%s\n"
       "HTTPD505E HTTPLUA: script \"%s\"", stream, failed, err, dsn, script);
}

/* Closes stdout or stderr.  Returns 0 when all that was written to it is in its
   data set, else reports it: print() and io.write() do not. */
static int close_output(FILE **fp, const char *stream, const char *script) {
  char dsn[sizeof((*fp)->dataset)];
  const char *failed = "write";
  int err = 0;

  /* errno of a write that failed while the script ran is long overwritten;
     the stream remembers which of the two errors it was */
  if (ferror(*fp))
    err = ((*fp)->flags & _FILE_FLAG_ENOSPC) ? ENOSPC : EIO;
  strcpy(dsn, (*fp)->dataset); /* fclose() frees the FILE */
  /* the last block is written here */
  if (fclose(*fp) && !err) {
    err = errno;
    failed = "close";
  }
  *fp = NULL;

  if (err)
    report_output(stream, failed, err, dsn, script);
  return err;
}

/* There is no Lua state to run the script in: say why on the console */
static void no_state(HTTPC *httpc, const char *script, const char *why) {
  wtof("HTTPD504E HTTPLUA: Lua not set up (%s), script \"%s\" not started",
       why, script);
  not_started(httpc);
}

/* NULL when HTTPD has none to give */
static SFCTX *sysfunc_ctx(HTTPD *httpd) {
  if (!httpx || !httpx->http_cgictx_get)
    return NULL;
  return http_cgictx_get(httpd, SF_EYE, sizeof(SFCTX));
}

/* Opens the libraries, installs http and os.exit, disables the system
   functions unless argument 2 is true and sets the search paths.
   All of it allocates, so it runs under lua_pcall(): a Lua error outside a
   protected call ends in abort(). */
static int open_state(lua_State *L) {
  const char *cgilua_path = getenv("CGILUA_PATH");
  const char *cgilua_cpath = getenv("CGILUA_CPATH");

  luaL_openlibs(L);
  if (!lua_toboolean(L, 2))
    sfblock(L);
  luaL_requiref(L, "http", open_http, 1);

  /* os.exit() of the Lua library calls exit(), which ends HTTPLUA where it
     stands: no answer, and the allocations of __start stay */
  lua_getglobal(L, "os");
  lua_pushvalue(L, 1); /* the SCRIPTEXIT of main_lua() */
  lua_pushcclosure(L, script_exit, 1);
  lua_setfield(L, -2, "exit");

  if (cgilua_path && cgilua_path[0])
    setLuaPath(L, cgilua_path);
  if (cgilua_cpath && cgilua_cpath[0])
    setLuaCPath(L, cgilua_cpath);

  return 0;
}

/* Returns the compiled script.  Under lua_pcall() because luaL_loadfilex()
   allocates outside lua_load(), for the chunk name and for its message. */
static int load_script(lua_State *L) {
  const char *filename = lua_touserdata(L, 1);

  if (luaL_loadfile(L, filename) != LUA_OK)
    return lua_error(L);
  return 1;
}

/* Runs the compiled script.  os.exit() comes back to the setjmp() from any
   depth, also through pcall() and coroutines.

   The script has a lua_pcall() of its own, inside the one of main_lua():
   lua_pcall() closes the to-be-closed variables of a failing script after the
   protected frames have been left.  With the outer one alone, this frame and
   its setjmp() would be gone by then, and os.exit() in such a __close would
   longjmp() into nothing.  The error goes on to the outer one. */
static int run_script(lua_State *L) {
  SCRIPTEXIT *ex = lua_touserdata(L, 2);

  lua_settop(L, 1);
  if (!setjmp(ex->env)) {
    int rc;

    ex->armed = 1;
    rc = lua_pcall(L, 0, 0, 0);
    ex->armed = 0; /* before lua_error(), which leaves this frame */
    if (rc != LUA_OK)
      return lua_error(L);
  }
  /* After os.exit() L is still inside the call that was left: no Lua calls
     here.  Returning 0 lets lua_pcall() of main_lua() restore L. */
  return 0;
}

/* os.exit([code [, close]]): close is ignored, the state is always closed */
static int script_exit(lua_State *L) {
  SCRIPTEXIT *ex = lua_touserdata(L, lua_upvalueindex(1));
  lua_Integer status;

  if (lua_isboolean(L, 1))
    status = lua_toboolean(L, 1) ? 0 : 1;
  else
    status = luaL_optinteger(L, 1, 0);

  /* a __gc or __close that runs after the script has ended has nothing to
     go back to: the error ends that function only */
  if (!ex->armed)
    return luaL_error(L, "os.exit: the script has already ended");

  ex->armed = 0;
  ex->called = 1;
  ex->status = status;
  longjmp(ex->env, 1);
  return 0; /* not reached */
}

/* The answer to a script that failed, unless a status is already sent.
   Returns 1 when it answered. */
static int answer_failed(HTTPC *httpc) {
  HTTPD *httpd = httpc->httpd;
  int answered = 0;

  if (!httpc->resp) {
    http_resp(httpc, 500);
    http_printf(httpc, "Content-Type: text/plain\r\n");
    http_printf(httpc, "\r\n");
    http_printf(httpc, "500 script failed\n");
    /* The answer is complete.  From this state on HTTPD refuses output, so a
       __gc of the script cannot append to it at lua_close(). */
    httpc->state = CSTATE_DONE;
    answered = 1;

    /* what print() and io.write() left in STDOUT is not sent */
    if (stdout) {
      fclose(stdout);
      stdout = NULL;
    }
  }

  return answered;
}

/* The script did not compile or ended with an error.  Answer 500 with a text
   that says nothing about it: the reason and the UFS path go to the console
   only.  Returns 1 when it answered. */
static int script_failed(lua_State *L, HTTPC *httpc, const char *script) {
  const char *s;
  /* Answer first: what follows allocates, so the garbage collector may run a
     __gc of the script that sends output. */
  int answered = answer_failed(httpc);

  s = lua_tostring(L, 1);
  if (s && strstr(s, "cannot open") && strstr(s, "No Error")) {
    wtof("HTTPD417I CGI Lua script \"%s\" does not exist", script);
  } else {
    /* Something went wrong, dump stack to console */
    wtof("HTTPD417E Error in CGI Lua script \"%s\"", script);
    dumpstack(L, "HTTPD418E");
  }

  return answered;
}

/* The script ended by os.exit().  Returns what lua_pcall() would have: 0, or
   LUA_ERRRUN for a failure status, which is then answered like a script error
   and sets *answered. */
static int script_exited(lua_State *L, HTTPC *httpc, const char *script,
                         lua_Integer status, int *answered) {
  /* Close the to-be-closed variables os.exit() jumped over while print()
     still has its STDOUT; an error in one changes nothing here. */
  lua_closethread(L, NULL);
  if (!status)
    return LUA_OK;

  *answered = answer_failed(httpc);
  wtof("HTTPD417E Error in CGI Lua script \"%s\"\n"
       "HTTPD418E os.exit() with status %ld", script, (long)status);
  return LUA_ERRRUN;
}

static int main_lua(HTTPD *httpd, HTTPC *httpc, const char *script) {
  int rc = 0;
  int answered = 0;
  lua_State *L = NULL;
  unsigned lines = 0;
  unsigned errors = 0;
  char dataset[256];
  SCRIPTEXIT ex;
  int sysfuncs;

  ex.armed = 0;
  ex.called = 0;
  ex.status = 0;

  // wtof("%s: enter script=\"%s\"", __func__, script);

  /* settled before the first script of this server runs */
  sysfuncs = sfallow(sysfunc_ctx(httpd), getenv(SF_SETTING));

  /* create new Lua state */
  L = luaL_newstate();
  if (!L) {
    no_state(httpc, script, "not enough memory");
    rc = LUA_ERRMEM;
    goto quit;
  }

  /* a C function without upvalues is pushed without an allocation */
  lua_pushcfunction(L, open_state);
  lua_pushlightuserdata(L, &ex);
  lua_pushboolean(L, sysfuncs);
  rc = lua_pcall(L, 2, 0, 0);
  if (rc != LUA_OK) {
    /* only a string: converting another value would allocate */
    no_state(httpc, script,
             lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "error");
    goto quit;
  }

  /* script is the full UFS path from SCRIPT_FILENAME */
  if (dscopy(dataset, sizeof(dataset), script)) {
    int status = readable(dataset);

    if (!status)
      goto doit;
    if (status == 503) {
      wtof("HTTPD503E HTTPLUA: script \"%s\" not read, "
           "file system not available", dataset);
      no_ufs(httpc);
      goto quit;
    }
    wtof("HTTPD404E HTTPLUA: script \"%s\" not found", dataset);
  } else {
    /* longer than dataset[]: not copied, not opened, same 404 */
    wtof("HTTPD404E HTTPLUA: script path too long (%u bytes)",
         (unsigned)strlen(script));
  }
  {
    char *uri = http_get_env(httpc, "REQUEST_PATH");

    http_resp(httpc, 404);
    http_printf(httpc, "Content-Type: text/plain\r\n");
    http_printf(httpc, "\r\n");
    http_printf(httpc, "HTTPLUA: script \"%s\" not found.\r\n",
                uri ? uri : script);
  }
  goto quit;

doit:
  lua_pushcfunction(L, load_script);
  lua_pushlightuserdata(L, dataset);
  rc = lua_pcall(L, 1, 1, 0);
  if (!rc) {
    lua_pushcfunction(L, run_script);
    lua_insert(L, -2); /* below the compiled script */
    lua_pushlightuserdata(L, &ex);
    rc = lua_pcall(L, 2, 0, 0);
    ex.armed = 0;
  }
  if (rc) {
    answered = script_failed(L, httpc, dataset);
  } else if (ex.called) {
    rc = script_exited(L, httpc, dataset, ex.status, &answered);
  }

  // dumpstack(L, __func__ );

#if 0  /* debugging */
	luaL_dostring(L, "if http.print then http.oprint = print, print = http.print end");
	luaL_dostring(L, "for n in pairs(_G) do print(n) end");	
	luaL_dostring(L, "print('-------------------------------')");	
	luaL_dostring(L, "for n in pairs(http) do print(n) end");	
	luaL_dostring(L, "print('-------------------------------')");	
	luaL_dostring(L, "print('http.server_version ' .. http.server_version)");	
	luaL_dostring(L, "for n,v in pairs(http.vars) do print(n..'='..v) end");	
	luaL_dostring(L, "print('-------------------------------')");	
	luaL_dostring(L, "print(\"Hello\")");
#endif /* debugging */

  /* create response using STDOUT dataseet */
  // wtof("%s: calling process_stdout(httpd, httpc)", __func__);
  if (!answered)
    lines = process_stdout(httpd, httpc, script);

  /* process any errors found in STDERR dataset */
  // wtof("%s: calling process_stderr(httpd, httpc, script)", __func__);
  errors = process_stderr(httpd, httpc, script);

quit:
  // wtof("%s: calling lua_close(L)", __func__);
  if (L)
    lua_close(L);

  if (!httpc->resp) {
    if (errors) {
      http_resp(httpc, 503);
      http_printf(httpc, "Content-Type: %s\r\n", "text/plain");
      http_printf(httpc, "\r\n");
      http_printf(httpc,
                  "One or more errors occurred processing your request\n");
    } else {
      http_resp(httpc, 200);
      http_printf(httpc, "Content-Type: %s\r\n", "text/plain");
      http_printf(httpc, "\r\n");
      http_printf(httpc,
                  "Well this is weird, that Lua script \"%s\" didn't return "
                  "any output.\n",
                  script);
    }
  }

  httpc->state = CSTATE_DONE;
  // wtof("%s: exit rc=%d", __func__, rc);

  // wtof("%s: exit rc=%d", __func__, rc);
  return rc;
}

static int setLuaPath(lua_State *L, const char *path) {

  lua_getglobal(L, "package");

  // wtof("%s: new path=\"%s\"", __func__, path);

  lua_pushstring(L, path); // push the new one
  lua_setfield(
      L, -2,
      "path"); // set the field "path" in table at -2 with value at top of stack
  lua_remove(L, -1); // get rid of package table from top of stack

  return 0; // all done!
}

static int setLuaCPath(lua_State *L, const char *path) {

  lua_getglobal(L, "package");

  // wtof("%s: new path=\"%s\"", __func__, path);

  lua_pushstring(L, path);      // push the new one
  lua_setfield(L, -2, "cpath"); // set the field "path" in table at -2 with
                                // value at top of stack
  lua_remove(L, -1);            // get rid of package table from top of stack

  return 0; // all done!
}

static void dumpstack(lua_State *L, const char *funcname) {
  int top = lua_gettop(L);
  int i;
  int j;
  char buf[256];
  char num[32];

  wtof("%s Stack Dump (%d)", funcname, top);
  for (i = 1, j = -top; i <= top; i++, j++) {
    sprintf(buf, "%3d (%d) %.12s", i, j, luaL_typename(L, i));
    switch (lua_type(L, i)) {
    case LUA_TNUMBER:
      /* wtof() has no floating point conversions, format the value here */
      snprintf(num, sizeof(num), "%g", lua_tonumber(L, i));
      wtof("%s %s", buf, num);
      break;
    case LUA_TSTRING:
      wtof("%s %s", buf, lua_tostring(L, i));
      break;
    case LUA_TBOOLEAN:
      wtof("%s %s", buf, (lua_toboolean(L, i) ? "true" : "false"));
      break;
    case LUA_TNIL:
      wtof("%s %s", buf, "nil");
      break;
    default:
      wtof("%s %p", buf, lua_topointer(L, i));
      break;
    }
  }
}

static int http_lua_print(lua_State *L) {
  HTTPD *httpd = cgihttpd();
  HTTPC *httpc = cgihttpc();
  int top = lua_gettop(L);
  int i;
  const char *p;
  char buf[80];

  // wtof("%s: enter top=%d", __func__, top);
  // wtof("%s: crt=%p httpd=%p httpc=%p", __func__, crt, httpd, httpc);

  for (i = 1; i <= top; i++) {
    if (i > 1)                           /* not the first element? */
      process_print(httpd, httpc, "\t"); /* add a tab before it */

    switch (lua_type(L, i)) {
    case LUA_TNUMBER:
      sprintf(buf, "%g", lua_tonumber(L, i));
      // wtof("%s: TNUMBER buf=\"%s\"", __func__, buf);
      process_print(httpd, httpc, buf);
      break;
    case LUA_TSTRING:
      p = lua_tostring(L, i);
      // wtof("%s: TSTRING p=\"%s\"", __func__, p);
      process_print(httpd, httpc, p);
      break;
    case LUA_TBOOLEAN:
      sprintf(buf, "%s", (lua_toboolean(L, i) ? "true" : "false"));
      // wtof("%s: TBOOLEAN buf=\"%s\"", __func__, buf);
      process_print(httpd, httpc, buf);
      break;
    case LUA_TNIL:
      p = "nil";
      // wtof("%s: TNIL p=\"%s\"", __func__, p);
      process_print(httpd, httpc, p);
      break;
    default:
      sprintf(buf, "%p", lua_topointer(L, i));
      // wtof("%s: default buf=\"%s\"", __func__, buf);
      process_print(httpd, httpc, buf);
      break;
    } /* switch */
    // lua_pop(L, 1);  /* pop result */
  } /* for */

  lua_settop(L, 0); /* clear stack */

#if 0
    CLIBCRT	*crt 		= __crtget();
	HTTPD	*httpd 		= crt->crtapp1;
	HTTPC	*httpc 		= crt->crtapp2;
	int 	top			= lua_gettop(L);  /* number of arguments */
	int i;

	for (i = 1; i <= top; i++) {  /* for each argument */
		const char *s = lua_tostring(L, i);  /* convert it to string */
		// wtof("%s: %3d \"%s\"", __func__, i, s);
		if (i > 1)  /* not the first element? */
			process_print(httpd, httpc, "\t");  /* add a tab before it */
		process_print(httpd, httpc, s);  /* print it */
		lua_pop(L, 1);  /* pop result */
	}
#endif

  process_print(httpd, httpc, "\n");
  // wtof("%s: exit", __func__);

  return 0;
}

static int create_lua_vars(lua_State *L) {
  HTTPD *httpd = cgihttpd();
  HTTPC *httpc = cgihttpc();
  unsigned count = array_count(&httpc->env);
  unsigned n;
  int i;
  char *p;
  char name[256];

  lua_createtable(L, 0, count);

  for (n = 0; n < count; n++) {
    HTTPV *env = httpc->env[n];

    if (!env)
      continue;

    for (i = 0; env->name[i]; i++) {
      p = &env->name[i];
      if (*p == '-') {
        name[i] = '_';
      } else {
        name[i] = *p;
        // name[i] = toupper(*p);
      }
    }
    name[i] = 0;

    lua_pushstring(L, env->value);
    lua_setfield(L, -2, name);
  }

  /* returning 1 table on top of stack */
  return 1;
}

static int open_http(lua_State *L) {
  luaL_Reg reg[] = {
      {"print", http_lua_print},
      {"publish", http_lua_publish},
      {NULL, NULL},
  };

  // dumpstack(L, __func__ );

  luaL_newlib(L, reg);

  // dumpstack(L, __func__ );

  /* create version */
  lua_pushstring(L, MBT_VERSION);
  lua_setfield(L, -2, "server_version");

  /* create vars table */
  create_lua_vars(L);
  lua_setfield(L, -2, "vars");

  // dumpstack(L, __func__ );
  return 1;
}

static int process_print(HTTPD *httpd, HTTPC *httpc, const char *buf) {
  int rc = 0;
  const char *p;

  if (!httpc->resp && __patmat(buf, "HTTP/?.? *")) {
    /* looks like a HTTP response header */
    char *tmp = strdup(buf);
    if (tmp) {
      char *p2;

      strtok(tmp, " ");             /* HTTP/1.0 */
      p2 = strtok(NULL, " ");       /* nnn */
      strtok(NULL, "");             /* OK or whatever */

      if (p2)
        httpc->resp = atoi(p2);
      free(tmp);
    }
  }

  if (!httpc->resp) {
    /* we don't have a HTTP response */
    http_resp(httpc, 200);
    for (p = buf; *p == ' '; p++)
      ;
    if (p[0] == '<') {
      /* looks like a HTML markup tag */
      http_printf(httpc, "Content-Type: %s\r\n", "text/html");
    } else {
      /* anything else */
      http_printf(httpc, "Content-Type: %s\r\n", "text/plain");
    }
    http_printf(httpc, "\r\n");
  }

  rc = http_printf(httpc, "%s", buf);

  return rc;
}

static int process_stdout(HTTPD *httpd, HTTPC *httpc, const char *script) {
  int lines = 0;
  FILE *fp = NULL;
  char *p = NULL;
  char buf[256];
  char ddstdout[12] = "DD:xxxxxxxx";
  char dsn[sizeof(stdout->dataset)];

  if (!stdout)
    goto quit;

  strcpy(&ddstdout[3], stdout->ddname);
  strcpy(dsn, stdout->dataset);
  if (close_output(&stdout, "STDOUT", script)) {
    output_incomplete(httpc);
    goto quit;
  }

  /* create response */
  errno = 0; /* report none rather than an older one */
  fp = fopen(ddstdout, "r");
  // wtof("%s: fopen(\"DD:STDOUT\",\"r\") fp=0x%08X", __func__, fp);
  if (!fp) {
    report_output("STDOUT", "open", errno, dsn, script);
    output_incomplete(httpc);
    goto quit;
  }

  while ((p = fgets(buf, sizeof(buf), fp))) {
    if (!lines) {
      if (!httpc->resp && __patmat(buf, "HTTP/?.? *")) {
        /* looks like a HTTP response header */
        char *tmp = strdup(buf);
        if (tmp) {
          char *p2;

          strtok(tmp, " ");             /* HTTP/1.0 */
          p2 = strtok(NULL, " ");       /* nnn */
          strtok(NULL, "");             /* OK or whatever */

          if (p2)
            httpc->resp = atoi(p2);
          free(tmp);
        }
      }

      if (!httpc->resp) {
        /* we don't have a HTTP response */
        http_resp(httpc, 200);
        while (*p == ' ')
          p++;
        if (p[0] == '<') {
          /* looks like a HTML markup tag */
          http_printf(httpc, "Content-Type: %s\r\n", "text/html");
        } else {
          /* anything else */
          http_printf(httpc, "Content-Type: %s\r\n", "text/plain");
        }
        http_printf(httpc, "\r\n");
      }
    }
    http_printf(httpc, "%s", buf);
    lines++;
  }

quit:
  if (fp)
    fclose(fp);

  return lines;
}

static int process_stderr(HTTPD *httpd, HTTPC *httpc, const char *script) {
  int errors = 0;
  FILE *fp = NULL;
  char *p = NULL;
  char buf[256];
  char ddstderr[12] = "DD:xxxxxxxx";

  (void)httpd;
  (void)httpc;

  if (!stderr)
    goto quit;

  strcpy(&ddstderr[3], stderr->ddname);
  /* reported only: the answer stays, and what did arrive is still logged */
  close_output(&stderr, "STDERR", script);

  fp = fopen(ddstderr, "r");
  // wtof("%s: fopen(\"DD:STDERR\",\"r\") fp=0x%08X", __func__, fp);
  if (!fp)
    goto quit;

  while ((p = fgets(buf, sizeof(buf), fp))) {
    if (!errors) {
      wtof("HTTPD500I CGI Program HTTPLUA script \"%s\"", script);
    }
    // wtodumpf(buf, strlen(buf), "%s: stderr", __func__);
    /* strip trailing newline */
    p = strrchr(buf, '\n');
    if (p)
      *p = 0;

    wtof("HTTPD501I %s", buf);
    errors++;
  }

quit:
  if (fp)
    fclose(fp);
  return errors;
}

static int free_alloc(const char *ddname) {
  int err = 1;
  unsigned count = 0;
  TXT99 **txt99 = NULL;
  RB99 rb99 = {.len = 0};

  // wtof("%s: enter ddname=\"%s\"", __func__, ddname);

  /* we want to unallocate the DDNAME */
  err = __txddn(&txt99, ddname);
  if (err)
    goto quit;

  count = arraycount(&txt99);
  if (!count)
    goto quit;

  /* Set high order bit to mark end of list */
  count--;
  txt99[count] = (TXT99 *)((unsigned)txt99[count] | 0x80000000);

  /* construct the request block for dynamic allocation */
  rb99.len = sizeof(RB99);
  rb99.request = S99VRBUN;
  rb99.flag1 = S99NOCNV;
  rb99.txtptr = txt99;

  /* SVC 99 */
  err = __svc99(&rb99);
  if (err) {
    // wtof("%s: err=%d error=0x%04X info=0x%04X", __func__, err, rb99.error,
    // rb99.info);
    goto quit;
  }

quit:
  if (txt99)
    FreeTXT99Array(&txt99);

  // wtof("%s: exit rc=%d", __func__, err);
  return err;
}

/* one console message for an allocation that did not happen; error and info
   are 0 when the request block never reached SVC 99 */
static void alloc_failed(const char *purpose, const RB99 *rb99) {
  wtof("HTTPD502E HTTPLUA: %s not allocated, SVC 99 error=%04X info=%04X",
       purpose, (unsigned)(unsigned short)rb99->error,
       (unsigned)(unsigned short)rb99->info);
}

static int alloc_temp(char *ddname, int stream) {
  int err = 1;
  unsigned count = 0;
  TXT99 **txt99 = NULL;
  RB99 rb99 = {.len = 0};
  char tempname[TMPDSN_SIZE];
  unsigned *psa = 0;
  unsigned short *ascb;

  // wtof("%s: enter ddname=\"%s\"", __func__, ddname);

  /* A name of its own for this request: MVS adds only date, second and job
     name to it, so a fixed one is the same for two servers of one job name. */
  ascb = __ascb(0);
  tmpdsn(tempname, stream, ascb[0x24 / 2] /* ASCBASID */,
         psa[0x21c / 4] /* PSATOLD: the TCB of this task */);

  /* we want the DDNAME returned to us */
  err = __txrddn(&txt99, NULL);
  if (err)
    goto quit;

  /* allocate this dataset */
  err = __txdsn(&txt99, tempname);
  if (err)
    goto quit;

  /* DISP=NEW */
  err = __txnew(&txt99, NULL);
  if (err)
    goto quit;

  /* BLKSIZE=27998 */
  err = __txbksz(&txt99, "27998");
  if (err)
    goto quit;

  /* LRECL=255 */
  err = __txlrec(&txt99, "255");
  if (err)
    goto quit;

  /* SPACE=...(pri,sec) */
  err = __txspac(&txt99, "15,15");
  if (err)
    goto quit;

  /* SPACE=CYLS */
  err = __txcyl(&txt99, NULL);
  if (err)
    goto quit;

  /* RECFM=VB */
  err = __txrecf(&txt99, "VB");
  if (err)
    goto quit;

  /* DSORG=PS */
  err = __txorg(&txt99, "PS");
  if (err)
    goto quit;

  count = arraycount(&txt99);
  if (!count)
    goto quit;

  /* Set high order bit to mark end of list */
  count--;
  txt99[count] = (TXT99 *)((unsigned)txt99[count] | 0x80000000);

  /* construct the request block for dynamic allocation */
  rb99.len = sizeof(RB99);
  rb99.request = S99VRBAL;
  /* S99NOMNT: with no volume that has room, fail here.  Without it SVC 99
     asks the operator for a device (IEF238D) and the request waits for the
     reply, with other allocations of the server queued behind it. */
  rb99.flag1 = S99NOCNV | S99NOMNT;
  rb99.txtptr = txt99;

  /* SVC 99 */
  err = __svc99(&rb99);
  if (err)
    goto quit;

  /* return DDNAME */
  memcpy(ddname, txt99[0]->text, 8);

quit:
  if (err)
    alloc_failed(stream == TMPDSN_STDERR ? "STDERR" : "STDOUT", &rb99);
  if (txt99)
    FreeTXT99Array(&txt99);

  // wtof("%s: exit rc=%d", __func__, err);
  return err;
}

static int alloc_dummy(char *ddname) {
  int err = 1;
  unsigned count = 0;
  TXT99 **txt99 = NULL;
  RB99 rb99 = {.len = 0};

  // wtof("%s: enter ddname=\"%s\"", __func__, ddname);

  /* we want the DDNAME returned to us */
  err = __txrddn(&txt99, NULL);
  if (err)
    goto quit;

  /* allocate dummy dataset */
  err = __txdmy(&txt99, NULL);
  if (err)
    goto quit;

  count = arraycount(&txt99);
  if (!count)
    goto quit;

  /* Set high order bit to mark end of list */
  count--;
  txt99[count] = (TXT99 *)((unsigned)txt99[count] | 0x80000000);

  /* construct the request block for dynamic allocation */
  rb99.len = sizeof(RB99);
  rb99.request = S99VRBAL;
  rb99.flag1 = S99NOCNV;
  rb99.txtptr = txt99;

  /* SVC 99 */
  err = __svc99(&rb99);
  if (err)
    goto quit;

  /* return DDNAME */
  memcpy(ddname, txt99[0]->text, 8);

quit:
  if (err)
    alloc_failed("STDIN", &rb99);
  if (txt99)
    FreeTXT99Array(&txt99);

  // wtof("%s: exit rc=%d", __func__, err);
  return err;
}

static int http_lua_publish(lua_State *L) {
  lua_pushinteger(L, 4);
  lua_pushstring(L, "publish: not available");
  return 2;
}
