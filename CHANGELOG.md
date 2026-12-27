# Changelog

What changes for someone who runs HTTPLUA or writes scripts for it.

## 1.0.0 (not released yet)

HTTPLUA is built with LIBC/370 (libc370) 2.30.2, up to now 2.6.1. The entries
below come with it.

### Fixed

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

### Changed

- `os.time{...}` reads the table as local time, as `os.date("*t")` writes it.
  Up to now it read it as GMT, so `os.time(os.date("*t"))` was off by the time
  zone offset. This matters where the offset is not zero (the system's, or `TZ`
  in `SYSENV`). A script that made up for the offset itself must stop doing so,
  and `os.time(os.date("!*t"))` is now off by the offset.
- Numbers are written as C writes them: `1e+20`, up to now
  `1.00000000000000E+20`. The last digit is rounded, up to now cut off:
  `math.sqrt(2)` is `1.4142135623731`, up to now `1.41421356237309`.
