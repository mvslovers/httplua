# Changelog

What changes for someone who runs HTTPLUA or writes scripts for it.

## 1.0.0 (not released yet)

HTTPLUA is built with LIBC/370 (libc370) 2.30.3, up to now 2.6.1. The entries
below come with it, except those on `os.exit()`, on the system functions, on
precompiled chunks, on the search path of `require()` and on the C stack, which
are changes in HTTPLUA itself.

### Fixed

- `os.exit()` ends the script, and the request is answered. Up to now it ended
  HTTPLUA in the middle of the script: the client got no answer, and each such
  request left three DD entries and about 30 KB of storage behind in HTTPD.
  `os.exit()`, `os.exit(true)` and `os.exit(0)` now answer the request as if
  the script had reached its end at this point: what it has written so far is
  sent, also a status line of its own. `os.exit(false)` and any other number
  give `500 script failed`; a status already sent by `http.print()` stays. The
  call has limits, for example inside a function that feeds `load()`: see
  "Ending a script with `os.exit()`" in the README
  ([#62](https://github.com/mvslovers/httplua/issues/62)).
- Requests that ran at the same time could use each other's temporary data
  sets. A script with `io.tmpfile()` or `os.tmpname()` then ended its request
  with `503` and abend `S213`
  ([#58](https://github.com/mvslovers/httplua/issues/58)).
- Some numbers were computed wrong: `2 ^ 10` gave `1023.99999999999979` and
  `10000000000 // 7` gave `1428571427.99999947690992`
  ([#70](https://github.com/mvslovers/httplua/issues/70)).
- `0 ^ -1` and `math.exp()` of a large number ended the request with abend
  `S0CF` or `S0CC`; a script that contains `0 ^ -1` did not run at all. Both
  now give `1e+73`, which stands in for infinity on this system.
- `math.log(0)` gave a large positive number; it now gives `-1e+73`.
- `os.date("%x")` gave unreadable text; it now gives the date as `01/31/26`.
- The string pattern classes `%p` and `%g` did not match `[`, `]` and `^`.
- `string.format()`: `%.3g` of 123.456 is `123`, `%05d` of -1 is `-0001`, and
  `%.3f` of 0.000123456 is `0.000`.
- Requests that ran at the same time could be refused with `503` and abend
  `U0801`, because HTTPD's region had no block of free storage large enough for
  the C stack of one more script. Each request now asks for 128 KB instead of
  256 KB ([#7](https://github.com/mvslovers/httplua/issues/7)).

### Changed

- `os.remove()`, `os.rename()`, `os.listcat()` and `os.dslist()`: a data set
  name or a level must not contain blanks, and blanks at its end are ignored.
- Without `CGILUA_PATH` or `LUA_PATH`, `require()` searches the same data sets
  in every installation: `LUA370.LUA`, `LUA370.LOCAL.LUA` and
  `LUA370.SHARE.LUA`. Up to now it searched `<userid>.LUA370.LUA` and
  `<userid>.LUA` before them, and the same two names under a TSO prefix.
  An installation that keeps modules in one of these data sets has to name it in
  `CGILUA_PATH` (in `SYSENV`), for example
  `CGILUA_PATH=HTTPD.LUA(?);LUA370.LUA(?)`. `CGILUA_PATH` replaces the whole
  list, so name the `LUA370.*` data sets in it too if they are still needed.
  `package.cpath` is shortened in the same way
  ([#89](https://github.com/mvslovers/httplua/issues/89)).
- HTTPLUA loads Lua source only. A precompiled (binary) chunk, such as `LUAC`
  output or the result of `string.dump()`, is refused with a Lua error,
  whichever way it is loaded: a requested script of this kind is answered with
  `500 script failed`, `load()` and `loadfile()` return `nil` and a message,
  `dofile()` and `require()` raise the error. A script that has to run has to be
  installed as source
  ([#85](https://github.com/mvslovers/httplua/issues/85)).
- `os.cmd`, `os.herc`, `os.storage`, `os.execute` and `os.wtor` are disabled
  unless the server configuration enables them: each returns `nil` and a
  message, and the script goes on. A server whose scripts use one of them needs the line
  `CGILUA_SYSFUNCS=YES` in the `SYSENV` or `ENVIRON` DD of HTTPD. It applies
  from the start of the server to its end, so restart HTTPD after changing it
  ([#76](https://github.com/mvslovers/httplua/issues/76)).
- `os.time{...}` reads the table as local time, as `os.date("*t")` writes it.
  Up to now it read it as GMT, so `os.time(os.date("*t"))` was off by the time
  zone offset. This matters where the offset is not zero (the system's, or `TZ`
  in `SYSENV`). A script that made up for the offset itself must stop doing so,
  and `os.time(os.date("!*t"))` is now off by the offset.
- Numbers are written as C writes them, with at most 14 significant digits. Up
  to now the 14 counted the digits after the decimal point: `1e20` is `1e+20`,
  up to now `1.00000000000000E+20`; `math.sqrt(2)` is `1.4142135623731`, up to
  now `1.41421356237309`; `1 / 30` is `0.033333333333333`, up to now
  `0.03333333333333`.
- With the smaller C stack, calls that nest on it (`pcall`, metamethods,
  `string.gsub` callbacks, `require` and the like, and the compiler for nested
  source) end earlier with `C stack overflow`. The levels that are left are
  under "C stack and region size" in the README.
