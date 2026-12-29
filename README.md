# httplua

**httplua** is the Lua CGI handler for the [httpd](https://github.com/mvslovers/httpd)
web server on classic **MVS 3.8j**. It embeds the
[lua370](https://github.com/mvslovers/lua370) Lua 5.4 engine and runs Lua scripts
from the UFS in response to HTTP requests — so you can write dynamic web
endpoints in Lua on a Hercules-emulated MVS system.

It was extracted from httpd (mvslovers/httpd#61) into a standalone project and
builds a single load module, **HTTPLUA**.

## Features

- Lua 5.4 scripting for HTTP requests (via the embedded lua370 engine)
- Scripts served from the **UFS** (ufsd), addressed by path
- EBCDIC-aware — scripts are in CP037; httpd translates their output for the
  client (see [Putting a script into UFS](#putting-a-script-into-ufs))
- Lua source only: a precompiled chunk (`LUAC` output, `string.dump()`) is
  refused

## Warning: a script uses data sets as the server

> [!WARNING]
> A script uses data sets with the rights of the server, **not** with the rights
> of the user who is logged on. `AUTH=` and `RES=` decide who may call a script.
> They do not limit the data sets that the script can use. **Never use a value
> from a request as a data set name without checking it.**

HTTPLUA does not log on as the user of the request. When a script opens a data
set, the security system checks the open against the identity that the HTTPD
address space has at that moment. Normally this is the user ID in `STCUSER` of
the HTTPD procedure (default `HTTPD`). A script on a public route and a script
behind a login have the same access to data sets. UFS files are different: they
are opened with the rights of the user of the request
(see [Files in a script](#files-in-a-script)).

A known defect ([httpd#176](https://github.com/mvslovers/httpd/issues/176)): the
identity belongs to the whole address space. mvsMF switches it to the user of
its request. When mvsMF requests overlap, that identity can also stay after they
have ended. A script can then open data sets with the rights of that user.

**Values from a request.** Everything in `http.vars` that comes from the client
(`QUERY_…`, `POST_…`, `HTTP_…`, `REQUEST_PATH`) can hold any text. Do not make
a data set name, or a part of one, from it. Keep the names that the script may
use in a list in the script and let the value select one of them. A name without
a `/` is a data set name, so a value used as a whole file name can leave UFS.
Checking for a `/` is not enough: a name that starts with `'` or `DD:` is not a
UFS path either. **Never give data from a request to `load()`:** it runs the
text as Lua code, and that code can do all that the script can do. Do not pass
such a value to `dofile()`, `loadfile()` or `require()` either, nor to one of the
[system functions](#system-functions-are-disabled-by-default) where they are
enabled.

**What the server's user ID may do.** What the security system allows this user
ID, it allows every script.

- Give it READ on the data sets that the server needs, and beyond that only the
  access that your scripts and server modules need.
- Give it no Operations authority, and do not connect it to the group `ADMIN` or
  `STCGROUP`.
- On the profiles that TK5 Update 6 and MVS/CE ship, `DATASET *` gives every
  user READ, so the server and every script can read each data set that no
  narrower profile protects. Give such data sets a profile of their own.

**When the logon of the server fails** (`HTTPD004W` or `HTTPD003W` at the
start), HTTPD goes on with the identity that the task was started with. If that
is `STC` in the group `STCGROUP`, it has ALTER on every data set on the stock
profiles, and so has every script. Stop HTTPD, correct the user ID and start it
again.

The HTTPD User's Guide describes this in
[Lua Scripts Run With the Identity of the Server](https://mvslovers.readthedocs.io/projects/httpd/en/latest/guide/ug-security.html#ug-security-lua).

## Who may put a script on the server

Let only people you trust put scripts on the server. HTTPLUA does not run a
script in a sandbox. A script, and each Lua module that it loads, runs inside
HTTPD with wide rights:

- It uses data sets with the rights of the server (see above).
- It has the whole `debug` library of Lua.
- It can write any text to the console with `os.wto()`. It can fill the console
  and imitate the messages of other programs, and a console automation also acts
  on an imitated message. It cannot issue a command this way.
- The system functions below are disabled unless you enable them. Disabling them
  does not make a sandbox.

So limit who may write to the directories and data sets that hold scripts and
Lua modules. Unless `CGILUA_PATH` or `LUA_PATH` sets another list, `require()`
looks for a module as a member of `LUA370.LUA`, `LUA370.LOCAL.LUA` and
`LUA370.SHARE.LUA` (see [Modules loaded with `require`](#modules-loaded-with-require)).
Limit also who may create these data sets.

## System functions are disabled by default

`os.cmd()` (operator command of MVS), `os.herc()` (command of Hercules),
`os.storage()` (read storage), `os.execute()` (run a program) and `os.wtor()`
(ask the operator and wait for the reply) act on the system as a whole. Each of
them returns `nil` and `disabled by the server configuration`, and the script
goes on.

To enable all five, add this line to the data set of the `SYSENV` DD of the
HTTPD procedure, or of the `ENVIRON` DD if there is no `SYSENV`:

```
CGILUA_SYSFUNCS=YES
```

- The value is `YES` in capitals; any other value leaves the functions disabled.
  Blanks before the name and around the `=` do not matter. To disable the
  functions again, remove the line or put a `*` in column 1, and restart HTTPD.
- If the procedure has neither DD, add one, without `FREE=CLOSE`:
  `//SYSENV   DD  DSN=SYS2.PARMLIB(HTTPENV),DISP=SHR`
- Restart HTTPD. The setting is read at the first request for a script after the
  start and applies until HTTPD stops.
- It applies to every script on every route, also on a public one.
- Let only the administrators of the server write this data set. The user ID of
  the server must not be able to write it: a script that can write it can enable
  the functions for the next start.

When they are enabled, the console shows once, at the first request for a
script:

```
HTTPD506I HTTPLUA: os.cmd, os.herc, os.storage, os.execute, os.wtor enabled
```

`HTTPD507E HTTPLUA: system functions disabled, no context block` means that
HTTPD had no context block left for HTTPLUA. The functions then stay disabled;
raise `CGI_CONTEXT_POINTERS` in the HTTPD parmlib member and restart HTTPD.

The HTTPD User's Guide shows a session in
[Functions That Act on the Whole System](https://mvslovers.readthedocs.io/projects/httpd/en/latest/guide/ug-security.html#ug-security-lua-sysfunc).

## Coming with HTTPLUA 1.1.0: data sets need a login

From HTTPLUA 1.1.0 on, a script needs a logged-in user to access data sets. A
script on a public route that uses data sets stops working with 1.1.0. Look for
such scripts now, and plan a route with a login for them (see
[Logins](#logins)).

## Building

httplua uses [mbt](https://github.com/mvslovers/mbt) 3 — a host build with the
**cc370** toolchain. MVS is only touched by `mbt deploy`.

### Prerequisites

- The **cc370** host toolchain (it also provides the **libc370** sysroot)
- **mbt 3** on your `PATH` (`mbt doctor` checks the toolchain too)
- An MVS 3.8j system reachable over IP (for `mbt deploy`), set up once per
  machine as an mbt target (`mbt target import .env --name <name>`, see mbt's
  `docs/MIGRATION.md`)

### Build

```bash
git clone https://github.com/mvslovers/httplua.git
cd httplua
mbt deps                 # stage lua370, httpd, ufsd
mbt build                # build/HTTPLUA (on the host)
mbt deploy               # -> HTTPLUA.DEV.LINKLIB
```

Dependencies (`mbt.toml`): `lua370` (the Lua engine, statically linked),
`httpd` (CGI interface), `ufsd` (UFS access). `libc370` is the cc370 sysroot.

### Test

```bash
mbt test                 # host tests
```

`test/live` has a test against a running HTTPD and UFSD: a script reads and
writes UFS files as the user of the request. See
[test/live/README.md](test/live/README.md).

## Installing / activating

HTTPLUA needs HTTPD 4.7.0 or later and UFSD 2.0. It works on the UFS session
that HTTPD gives it, so both have to be built against libufs 2.0; a build of
HTTPLUA for UFSD 1.x does not belong under such an HTTPD.

1. Copy the `HTTPLUA` member from the deploy LINKLIB into httpd's load library
   (e.g. `HTTPD.LINKLIBT`).
2. Configure routing + the script root in the httpd parmlib member (`DD:HTTPPRM`):
   ```
   UFS=1
   DOCROOT=/www
   MOD=HTTPLUA *.lua
   ```
3. Restart httpd (it loads `MOD=` modules at startup).

A script at UFS `/www/hello.lua`:

```lua
print("Hello, World!")
```

is then reachable at `http://host:port/hello.lua`. The file has to be in CP037,
see the next section.

## Putting a script into UFS

HTTPLUA reads a script as it is stored and does not convert it. A script in UFS,
and a module that it loads with `require`, must be in code page **CP037**, with
the EBCDIC new line (`X'15'`) at the end of each line.

**`ufsd-utils cp` alone does not store a script like that**, with or without
`-t`:

| Command | The script is stored in | Result |
|---|---|---|
| `ufsd-utils cp -t` | IBM-1047 | `^`, `[` and `]` are other characters for Lua: `t[1]` is a syntax error, and `("ab"):match("^a")` returns `nil` |
| `ufsd-utils cp` | ASCII, because `.lua` is not one of its text types | syntax error |

Convert the script on your workstation and copy the result in binary:

```sh
iconv -f ASCII -t IBM037 app.lua > app.tmp &&
LC_ALL=C tr '\045' '\025' < app.tmp > app.cp037 &&
ufsd-utils cp -b app.cp037 web.img:/app.lua
```

- `web.img` is the disk image that UFSD mounts at `DOCROOT` (here `/www`), so
  `web.img:/app.lua` is the script `/www/app.lua`. To make the image, see
  [Building a Web Root Image](https://mvslovers.readthedocs.io/projects/httpd/en/latest/guide/ug-static.html#ug-static-image)
  in the HTTPD User's Guide; it needs `ufsd-utils` 2.0.0 or later.
- The `tr` step is needed. `iconv` writes a line feed as `X'25'`, which does not
  end a line for Lua: the whole file is then one line, and a script that starts
  with a comment does nothing and reports no error.
- `app.lua` is ASCII text with LF line ends. `iconv` stops at the first character
  that is not ASCII, also in a comment, and then nothing is copied.
- `cp` does not overwrite. To replace a script, remove the old one first:
  `ufsd-utils rm web.img:/app.lua`.

Then send the image to MVS. The upload replaces the whole disk, so anything that
was written to it on MVS is lost, and UFSD must not have it mounted: stop UFSD
(`/P UFSD`), upload, and start it again (`/S UFSD`).

```sh
ufsd-utils upload --replace --dsn HTTPD.WEBROOT.UFS web.img
```

Use the data set name of your disk. The connection settings of `upload` are in
the [ufsd-utils User's Guide](https://github.com/mvslovers/ufsd-utils/blob/main/docs/user-guide.md#upload-an-image-to-mvs).

### Script output

What a script prints is translated with the table that `CODEPAGE=` in the HTTPD
parmlib member selects. Use `CODEPAGE=CP037`, which is also the default. With
`IBM1047` or `LEGACY`, the `[`, `]` and `^` that a script prints reach the client
as other characters.

This is about scripts only. HTTPD sends its static text files as IBM-1047
whatever `CODEPAGE=` says, so copy `.html`, `.css` and the like with
`ufsd-utils cp` as usual.

### When a script does not load

A script that Lua cannot compile is a script that fails: see the next section.

HTTPLUA loads Lua source only. A precompiled chunk, such as `LUAC` output or the
result of `string.dump()`, fails with
`precompiled chunk refused, only Lua source is loaded`: a requested script of
this kind is answered `500 script failed`, `load()` and `loadfile()` return
`nil` and the message, `dofile()` and `require()` raise it. With the mode `t`,
`load()` and `loadfile()` give the message of Lua itself. Install the source.

## When a script fails

A script fails when it does not compile, ends with a Lua error or ends itself
with a failure status (see
[Ending a script with `os.exit()`](#ending-a-script-with-osexit)). The client is
then answered

```
500 script failed
```

with `Content-Type: text/plain`. The answer says nothing about the error. What
the script had written with `print()` or `io.write()` is not sent, also not a
status line of its own: that output is held back until the script ends.

`http.print()` sends at once. A script that has used it before it fails keeps
the status that was sent, and the client gets no sign of the error. What it had
written with `print()` follows the output of `http.print()`.

The reason is on the console, for example:

```
HTTPD417E Error in CGI Lua script "/www/app.lua"
HTTPD418E Stack Dump (1)
  1 (-1) string /www/app.lua:3: boom
```

## Ending a script with `os.exit()`

`os.exit()` ends the script, not HTTPD and not the request. It works from any
place in the script, also from inside `pcall()` or a coroutine.

| Call | The request |
|---|---|
| `os.exit()`, `os.exit(true)`, `os.exit(0)` | is answered as if the script had reached its end at this point: what it has written so far is sent, also a status line of its own |
| `os.exit(false)`, `os.exit(1)`, any other number | is handled like a script that fails: `500 script failed`, and a status already sent stays |

A script that fails this way leaves on the console:

```
HTTPD417E Error in CGI Lua script "/www/app.lua"
HTTPD418E os.exit() with status 1
```

The Lua state is always closed, whatever the second argument of `os.exit()`
says. Pending to-be-closed variables (`<close>`) outside a coroutine are closed,
and what they `print()` is part of the output. Those inside a coroutine are not
closed: their `__close` never runs, and no message tells so. Do not leave output
or unfinished work to it. Finalizers (`__gc`) that run when the state is closed
can no longer add to the answer.

Do not call `os.exit()` inside a function that feeds `load()`, nor from a `__gc`
function that may run while Lua compiles (`load()`, `loadfile()`, `require()`).
The request is answered, but each one can leave a few KB of storage behind in
HTTPD, and `loadfile()` and `require()` do not close the file they were reading.

## When a script's output is incomplete

What a script writes with `print()` and `io.write()` is held back in a data set
until the script ends. When not all of it gets there, for example because there
is no space left for it, or when the data set cannot be read back, none of it is
sent. The client is answered

```
500 script output incomplete
```

with `Content-Type: text/plain`. `print()` gives the script no sign of this, so
it runs to its end. The console names the data set and the script:

```
HTTPD505E HTTPLUA: STDOUT incomplete, write failed, errno=28, DSN=SYS26361.T061615.RA000.HTTPD.AAAJG5KL
HTTPD505E HTTPLUA: script "/www/app.lua"
```

- `write failed`: the data could not be written while the script ran.
  `close failed`: the last block could not be written when the script had ended.
  `open failed`: the data set could not be opened for reading.
- `errno=28`: no space, also when a data set is full in its 16th extent.
  `errno=5`: an I/O error. After `open failed` the value can be 0: the system
  gave none.

A script that has used `http.print()` keeps the status that was sent. Nothing
that it wrote with `print()` or `io.write()` follows, and the client gets no sign
of the error.

The same message with `STDERR` means that not everything the script wrote to
`io.stderr` was kept. It does not change the answer, and the lines that are
there follow as `HTTPD501I`.

## When a script is not started

Each request writes the standard output and the standard error of its script to
two temporary data sets. Each of them has 15 cylinders of primary and 15
cylinders of secondary space on a PUBLIC or STORAGE volume, and requests that
run at the same time each have their own pair. So the work volumes need room for
30 cylinders for every script request that runs at the same time.

When a request cannot allocate or open these data sets, or its standard input,
the script does not run. The client is answered

```
500 script not started
```

with `Content-Type: text/plain`. The console says why, for example:

```
HTTPD502E HTTPLUA: STDOUT not allocated, SVC 99 error=0218 info=0000
```

- The message names the file that was not allocated: `STDIN`, `STDOUT` or
  `STDERR`.
- `error` and `info` are the error and information codes that dynamic allocation
  (SVC 99) returned, in hex. A lack of space on the work volumes shows as
  `error=0218`. `error=0000 info=0000` means that the request never reached
  SVC 99.
- A file that is allocated but cannot be opened gives
  `Unable to open STDOUT DD:…` (or `STDERR`, `STDIN`), with its DD name.

A request for which there is no space fails at once: HTTPLUA does not ask the
operator for a volume. When there is room again, requests are served as before;
HTTPD does not have to be restarted.

The answer is the same when there is not enough memory to set up Lua for the
request. The console then shows:

```
HTTPD504E HTTPLUA: Lua not set up (not enough memory), script "/www/app.lua" not started
```

When the memory runs out later, while the script is compiled or runs, the
script fails (see [When a script fails](#when-a-script-fails)), and the console
message ends with `not enough memory`.

## C stack and region size

HTTPLUA asks for 128 KB of C stack for each request, as one block in the region
of HTTPD. The interpreter, the data of the script and its output come on top.

### Nesting

Calls that nest on the C stack are limited by it: `pcall`, metamethods,
`string.gsub` callbacks, `table.sort` comparators, `coroutine.resume`,
`require`, and the compiler for nested source. Before the stack is used up, Lua
ends such a call with the error `C stack overflow`, which `pcall` catches; a
script that does not catch it is answered `500 script failed`. Recursion from one
Lua function into another does not use the C stack.

Levels reached by a script that does nothing else:

| Recursion through | Levels |
|---|---|
| `__index` table as the replacement of `string.gsub` | 41 |
| `string.gsub` callback | 46 |
| `pcall` | 63 |
| `require` | 88 |
| `__add` | 103 |
| source: functions inside functions | at least 50 |
| source: parentheses, tables, calls | at least 100 |

At the deepest level a library function that itself has to call Lua or C can
fail with the same error, for example `string.rep` with a result of more than a
few hundred bytes.

### Region size

**Keep `REGION=8M`**, the value of the HTTPD procedure. It was measured with
`MAXTASK` at its default of 9 and 8 requests at a time, 80 in a run, three
runs for each size. Every script wrote a file of its own to UFS and read it back
in several ways for 6 to 10 seconds. The system was MVS/CE with 2 CPUs.

| File of each request | Requests | 503 | 500 `not enough memory` |
|---|---|---|---|
| 36 KB | 240 | 0 | 0 |
| 76 KB | 240 | 0 | 4 |

This is not a limit that holds for every script. Scripts that hold more data, or
more requests at once, can run out of memory:

- If there is no block of 128 KB left, the script does not start. The request is
  answered `503 External program HTTPLUA failed with U0801 ABEND`, and the
  console shows `@@CRT0 - No storage for C stack`.
- If memory runs out while the script runs, it fails (see
  [When a script fails](#when-a-script-fails)) with `not enough memory`.

In both cases, lower `MAXTASK` in the HTTPD parmlib member, so that fewer
requests run at the same time.

## Routes and logins

httplua runs one file: the script that HTTPD names for the request. HTTPD names
it only on an extension route, that is, a route whose pattern starts with `*.`.

A request on a prefix pattern (`/lua/*`) or on an exact path (`/lua/admin.lua`)
is answered with 404 and no script runs. Replace such routes with extension
routes. For each such request that reaches httplua, the console shows:

```
HTTPD404E HTTPLUA: the server named no script for this request
```

Write the pattern on the `MOD=` line. Without one, `MOD=HTTPLUA` claims
`*.httplua`.

### Logins

A route without `AUTH=` or `RES=` is public. `AUTH=` belongs to the route, so
all scripts of one suffix share it. To leave some scripts open and protect the
rest, give the open ones a suffix of their own and list their route first,
because HTTPD uses the first route that matches:

```
MOD=HTTPLUA *.pub.lua AUTH=NONE
MOD=HTTPLUA *.lua     AUTH=BASIC
```

- **Write the suffix of a file exactly as the route writes it.** The match is
  case sensitive. A file `report.LUA` does not match `*.lua`: HTTPD serves it
  as a file, so a client gets its source, and the login of the script route
  does not apply.
- **Do not give a script directly below `DOCROOT` a name that starts with
  `login.` or `favicon.`.**

### While UFSD is not available

While UFSD is stopped, a request for a script is answered
`503 file system not available`, as HTTPD answers a request for a file. The
script could not be looked up, so the answer is the same whether it exists or
not. Once UFSD runs again the same request is served; HTTPD does not have to be
restarted. The console shows for each such request:

```
HTTPD503E HTTPLUA: script "/www/hello.lua" not read, file system not available
```

The answer is also 503 when HTTPD has no file system session for the request for
another reason: HTTPD runs without UFS, or UFSD refused the identity of the user
(`HTTPD046E`). HTTPD itself answers 404 for a file in those two cases.

### Modules loaded with `require`

Without `CGILUA_PATH` or `LUA_PATH`, `require()` looks for a module as a member
of three data sets, in this order:

1. `LUA370.LUA`
2. `LUA370.LOCAL.LUA`
3. `LUA370.SHARE.LUA`

To load modules from other places, set `CGILUA_PATH` in the data set of the
`SYSENV` DD of the HTTPD procedure, or of the `ENVIRON` DD if there is no
`SYSENV`, and restart HTTPD. A procedure that has neither DD needs one, see
[System functions are disabled by default](#system-functions-are-disabled-by-default).
The value is a list of templates, separated by `;`, in which `?` stands for the
module name. A template names a data set, such as `HTTPD.LUA(?)`, or a UFS file,
such as `/www/lib/?.lua`:

```
CGILUA_PATH=HTTPD.LUA(?);LUA370.LUA(?)
```

- `CGILUA_PATH` replaces the whole list. Name in it each of the `LUA370.*` data
  sets that you still need.
- Keep the value on one line; a line cannot be continued.
- `LUA_PATH` works too, and there `;;` stands for the default list:
  `LUA_PATH=HTTPD.LUA(?);;`. In `CGILUA_PATH`, `;;` has no such meaning. When
  both are set, `CGILUA_PATH` applies.
- Both apply to `require` only and have no part in choosing the script of a
  request.

## Files in a script

`io.open()`, `io.lines()`, `io.input()` and `io.output()` take a file in UFS or
an MVS data set or DD name. The name decides which, and only that one is tried:

| Name | Opens |
|---|---|
| has a `/`: `/data/list.txt` | a file in UFS |
| starts with `'`, `DD:` or `*` | a data set, DD or SYSOUT |
| anything else: `SYS2.PARMLIB(X)`, `list.txt` | a data set |

Give a UFS file as a path with a `/`. A UFS file is opened with the rights of
the user of the request, or as _nobody_ when the request has no login.

Limits of UFS files:

- **The modes are `r` and `w`** (also `rb`, `wb`). `w` empties an existing file.
  Appending and update are not supported: `a` and every `+` mode are refused
  before the file is touched.
- `f:seek()` is not supported and returns an error.
- `f:setvbuf()` is accepted and changes nothing: every write is passed to UFSD
  at once.

A failed call returns `nil`, a message such as
`/data/list.txt: permission denied` and a number; `io.lines()`, `io.input()` and
`io.output()` raise an error when they cannot open a file. When a write fails, for example on a full
file system, later writes, `flush` and `close` of that file report it too.

In `os.remove()`, `os.rename()`, `os.listcat()` and `os.dslist()`, a data set
name or a level must not contain blanks; blanks at its end are ignored.

## Acknowledgments

Built on **httpd** and the **lua370** Lua port (originally by Michael Dean
Rayborn) for the MVS 3.8j community. Lua is by Roberto Ierusalimschy, Waldemar
Celes, and Luiz Henrique de Figueiredo (PUC-Rio).

## License

[MIT License](LICENSE)
