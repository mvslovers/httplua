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
- EBCDIC-aware — Lua source and output are EBCDIC; httpd handles the wire codepage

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

is then reachable at `http://host:port/hello.lua`.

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

`CGILUA_PATH` sets Lua's `package.path`, a `;`-separated list of templates such
as `/www/lib/?.lua`. httplua reads it from the `SYSENV` or `ENVIRON` DD of
HTTPD. It applies to `require` only and has no part in choosing the script of a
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
the user of the request; on a public route that is nobody.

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

## Acknowledgments

Built on **httpd** and the **lua370** Lua port (originally by Michael Dean
Rayborn) for the MVS 3.8j community. Lua is by Roberto Ierusalimschy, Waldemar
Celes, and Luiz Henrique de Figueiredo (PUC-Rio).

## License

[MIT License](LICENSE)
