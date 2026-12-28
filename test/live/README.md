# Live tests

Checks against a running HTTPD with HTTPLUA. They change files, so run them on a
throwaway system only.

## `ufs-user.py`: a script uses UFS as the user of its request

HTTPLUA opens UFS files with the rights of the user of the request; without a
login that is nobody. The test sends requests to a small script, `ufsuser.lua`,
which reads a file with `loadfile()` and `io.open()` and writes it with
`io.open(path, "w")`:

| File | Mode | The owner | Another user | Without a login |
|---|---|---|---|---|
| `/luatest/priv.lua` | 0600 | reads and writes | refused | refused |
| `/luatest/open.lua` | 0666 | reads and writes | reads and writes | reads and writes |

After each refused write the owner reads the file again: the content must be the
old one. `open.lua` shows that the refusals come from the mode of the file and
not from something else.

### What it needs

- HTTPD and UFSD at the levels the [README](../../README.md) names, and HTTPLUA
  from the build under test.
- Two users who can log in to HTTPD: the owner, and another user. Both have a
  line in `/etc/passwd` of the UFS root, with different uids. The other user must
  not have uid 0.
- A small UFS file system for the test, mounted read-write at `/luatest`. Its
  root directory belongs to the owner and has mode 0755, which is what
  `ufsd-utils create` makes. The directory `/luatest` has to exist in the file
  system above it.
- Python 3 on the host; no other packages.

### Set it up

1. Make the disk, with the uid and gid of the owner, upload it and mount it:

   ```bash
   ufsd-utils create luatest.img --size 1M --uid UID --gid GID
   ```

   In the UFSD parmlib member:

   ```
   MOUNT    DSN(your.luatest.dsn)  PATH(/luatest)  MODE(RW)
   ```

2. Copy the script into the document root of HTTPD, once for each route:

   ```bash
   ufsd-utils cp -t test/live/ufsuser.lua www.img:/ufsuser.lua
   ufsd-utils cp -t test/live/ufsuser.lua www.img:/ufsuser.pub.lua
   ```

3. Give HTTPD the two routes, the public one first:

   ```
   MOD=HTTPLUA *.pub.lua AUTH=NONE
   MOD=HTTPLUA *.lua     AUTH=BASIC
   ```

4. Start UFSD and HTTPD, then make the two test files. The user of the mbt target
   becomes their owner:

   ```bash
   mbt test --mvs --only TSTUFSPM --target NAME
   ```

   The summary must not say `0 PASS`. Where UFSD does not answer or `/luatest`
   is missing, `TSTUFSPM` makes nothing and still ends with 0. The reason is then
   in `build/test-runner.spool` (`TSTUFSPM skipped: ...`).

### Run it

```bash
export HTTPLUA_TEST_OWNER=USER:PASSWORD     # the user of step 4
export HTTPLUA_TEST_OTHER=USER:PASSWORD
python3 test/live/ufs-user.py http://HOST:PORT
```

The last line is `RESULT ok` or `RESULT FAILED n`, the exit code 0 or 1. The test
can be repeated without step 4: it writes new content each time, and that does
not change the mode of a file.

### Check the test itself

```bash
python3 test/live/ufs-user.py http://HOST:PORT --private open
```

This expects the refusals on `open.lua`, which is open to everybody, so it has to
end with `RESULT FAILED`.

## `script-error.py`: a script that fails is answered 500

The test asks for `scripterr.lua`, which ends in the way the `case` parameter
names, and for `scriptsyn.lua`, which does not compile. It checks status and
body of every case, and that the request after a failing one is answered
normally. It changes no file.

A script that has used `http.print()` before it fails keeps the status it sent.
`http.publish()` sends nothing, so it ends in 500 like the other cases.

### Set it up

1. Put both scripts into the document root of HTTPD in CP037, with
   `ufsd-utils cp -b`:

   ```bash
   for f in scripterr.lua scriptsyn.lua; do
     iconv -f ASCII -t IBM037 test/live/$f | LC_ALL=C tr '\045' '\025' > $f.cp037
     ufsd-utils cp -b $f.cp037 www.img:/$f
   done
   ```

2. Give them a public route, with the document root `/www`:

   ```
   MOD=HTTPLUA *.lua AUTH=NONE
   ```

### Run it

```bash
python3 test/live/script-error.py http://HOST:PORT
```

The last line is `RESULT ok` or `RESULT FAILED n`, the exit code 0 or 1.

## `os-exit.py`: `os.exit()` ends the script, not the request

The test asks `osexit.lua` for one way of calling `os.exit()` after the other,
the `case` parameter names it: from the script itself, from `pcall()` and
coroutines, from `__close` and `__gc` functions, also from those that run while
a failing script is unwound, with a success and with a failure status. It
checks status and body of every case, and that the request after it is answered
normally. It changes no file.

### Set it up

Put `osexit.lua` into the document root of HTTPD in CP037, as for the scripts
of `script-error.py`, and give it a public route:

```
MOD=HTTPLUA *.lua AUTH=NONE
```

### Run it

```bash
python3 test/live/os-exit.py http://HOST:PORT
```

The last line is `RESULT ok` or `RESULT FAILED n`, the exit code 0 or 1.
`--repeat 20` sends the whole list twenty times.

With a module built from sources that lack the fix for #62, most cases get no
answer at all. Without the fix for #83, `unwind`, `unwinddeep`, `unwindgc`,
`unwindtwo` and `unwindfalse` end in `503` with abend `S0C1`.

## `sysfunc.py`: the system functions are disabled unless enabled

The test asks `sysfunc.lua`, which calls `os.cmd`, `os.herc`, `os.storage`,
`os.execute` and `os.wtor` with a harmless argument and without one, also
through `require`, the registry and a coroutine. `os.wtor` with a text waits
for the operator, so the script makes that call only after `os.wtor()` without
an argument was refused. Without `--enabled` every call has to give `nil`
and a message, also when the request names `CGILUA_SYSFUNCS` in a header or in
its query. It changes no file.

### Set it up

1. Put `sysfunc.lua` into the document root of HTTPD in CP037, as for the
   scripts of `script-error.py`, and give it a public route:

   ```
   MOD=HTTPLUA *.lua AUTH=NONE
   ```

2. Give HTTPD a `SYSENV` DD, without `FREE=CLOSE`, on a data set you can change
   while the server runs.

### Run it

```bash
python3 test/live/sysfunc.py http://HOST:PORT              # without the setting
python3 test/live/sysfunc.py http://HOST:PORT --enabled    # CGILUA_SYSFUNCS=YES
```

The setting counts from the first request of a server on. So check also that
changing it changes nothing until HTTPD is restarted, in both directions. After
a restart with `YES`, `--parallel 8` sends the first requests at once; the
console then shows `HTTPD506I` once.

With a module built from sources that lack the setting, every call runs, so the
run without `--enabled` fails.

## `alloc-fail.py`: a request without memory for Lua is answered 500

The test refuses Lua's requests for memory from the N-th one on, for
N = 1, 2, 3 and so on, until the script is served: creating the state, opening
the libraries, installing `http`, setting the search paths, loading and running
the script. It expects `500 script not started` or `500 script failed`, and
after each of these a normal answer to the next request. It changes no file.

The module under test is not the one that ships: `prepare` copies the sources
and hooks `failalloc.c.in` into the allocator of the copy.

### Set it up

1. Make the copy, then build and deploy it as usual:

   ```bash
   python3 test/live/alloc-fail.py prepare /some/new/dir
   cd /some/new/dir && mbt deps && mbt build && mbt deploy --target NAME
   ```

2. Put `allocfail.lua` into the document root of HTTPD in CP037, as for the
   scripts of `script-error.py`, and give it a public route:

   ```
   MOD=HTTPLUA *.lua AUTH=NONE
   ```

3. To cover the search paths too, give HTTPD a `SYSENV` DD that sets
   `CGILUA_PATH` and `CGILUA_CPATH`. Code it without `FREE=CLOSE`: HTTPLUA
   reads it in every request.

### Run it

```bash
python3 test/live/alloc-fail.py run http://HOST:PORT
```

Every N is two requests. A full run is about 850 requests and takes some 20
minutes on a system with one CPU.
`--only 1,50,200` asks for single values of N. The last line is `RESULT ok` or
`RESULT FAILED n`, the exit code 0 or 1. The console names the refused request
(`FAILALLOC from request N`).

With a module built from sources that lack the fix, a request abends (`503`,
`S0C4`) or gets no answer at all.

## `output-full.py`: output that does not fit is answered 500

The test asks `outfull.lua` for more and more lines until the answer no longer
comes back whole. It then checks one line too many (the last block fails when
the data set is closed), much more than that (a write fails while the script
runs), the same after `http.print()`, the same on `io.stderr`, and a STDOUT data
set that cannot be read back. An answer is either complete or
`500 script output incomplete`, and the request after a failing one is answered
normally. It changes no file.

The module under test is not the one that ships: `prepare` copies the sources
and gives the two temporary data sets one track each, on a 3380, instead of
15 cylinders.

### Set it up

1. Make the copy, then build and deploy it as usual:

   ```bash
   python3 test/live/output-full.py prepare /some/new/dir
   cd /some/new/dir && mbt deps && mbt build && mbt deploy --target NAME
   ```

   `--unit` names another device type. Two other values of `--space` are for
   single requests by hand, such as `/outfull.lua?out=12000`:

   - `--space 1,1`: the data sets grow to 16 extents, so much more output fits.
     The console shows `errno=28` when the sixteenth is full.
   - `--space 1,20000`: no volume has room for the secondary extent, as when
     the work volumes are full. The console shows `errno=28`.

2. Put `outfull.lua` into the document root of HTTPD in CP037, as for the
   scripts of `script-error.py`, and give it a public route:

   ```
   MOD=HTTPLUA *.lua AUTH=NONE
   ```

### Run it

```bash
python3 test/live/output-full.py run http://HOST:PORT
```

The last line is `RESULT ok` or `RESULT FAILED n`, the exit code 0 or 1. Then
look at the console:

- each `500` has its `HTTPD505E` message: `close failed` for one line too many,
  `write failed` for four times as many, `open failed` for the last case, each
  with `errno=28` except the last one;
- for `io.stderr`, the largest number of lines that fits gives no message, one
  more gives `STDERR incomplete, close failed`, and four times as many gives
  `STDERR incomplete, write failed`. The answer is the same all three times.

HTTPD writes every line that arrives in STDERR to the console, about a thousand
in all.

With a module built from sources that lack the fix, the answers are `200` with a
part of the output, or with the text about a script without output, and there is
no `HTTPD505E`.

## `tmpfiles.py`: concurrent requests get their own temporary files

Many requests run at the same time. Each writes its own ID into a temporary
file, keeps it open, reads it back and sends what it read: first with
`io.tmpfile()`, then with `io.open(os.tmpname(), "w+")`. Every line of every
answer is compared. It changes no file.

### Set it up

1. Put `tmpfiles.lua` into the document root of HTTPD in CP037, as for the
   scripts of `script-error.py`, and give it a public route:

   ```
   MOD=HTTPLUA *.lua AUTH=NONE
   ```

2. For the test with several servers, start them under the same job name, each
   on a port of its own.

### Run it

```bash
python3 test/live/tmpfiles.py http://HOST:PORT
python3 test/live/tmpfiles.py http://HOST:PORT1 http://HOST:PORT2 --parallel 24
```

`--count` (200), `--parallel` (12) and `--timeout` (600 seconds for a whole
answer) set the size of a run, `--how` picks `tmpfile` or `tmpname`, `--spin`
and `--lines` keep a script longer at work. A run prints how many answers were
right, `503`, missing or wrong, and the longest one, and asks each server once
more afterwards. The last line is `RESULT ok` or `RESULT FAILED n`, the exit
code 0 or 1.

On a busy host 200 requests can take more than ten minutes.

With a module built against LIBC/370 before 2.30.2, some requests end in `503`
with abend `S213`, and the console shows `IEC143I 213-04`. How many depends on
how many allocate in the same second.

## `numbers.py`: a script prints its numbers right

`numbers.lua` prints `2 ^ 10` and `10000000000 // 7`; the test expects `1024.0`
and `1428571428.0`. Set up `numbers.lua` as `tmpfiles.lua` above, then:

```bash
python3 test/live/numbers.py http://HOST:PORT
```

## `source-only.py`: HTTPLUA loads Lua source only

The test asks `srconly.lua` to load a precompiled chunk in one way after the
other, the `case` parameter names it: `load()` with and without a mode and with
a function, inside `xpcall()`, `loadfile()`, `dofile()` and `require()`. Each
has to be refused, the script has to go on, and the request after it has to be
answered. The requested script `srcbin.lua` is such a chunk itself and is
answered `500 script failed`. The same ways are then tried with source, which
has to load. It changes no file.

### Set it up

1. Put `srconly.lua` and `srctext.lua` into the document root of HTTPD in CP037,
   as for the scripts of `script-error.py`, and give them a public route, with
   the document root `/www`:

   ```
   MOD=HTTPLUA *.lua AUTH=NONE
   ```

2. Make `srcbin.lua`, the precompiled form of `srctext.lua`. A chunk depends on
   the system it was compiled on, so the server under test makes it:

   ```bash
   python3 test/live/source-only.py http://HOST:PORT --make .
   ```

3. Put `srcbin.lua` next to the other two, byte for byte:

   ```bash
   ufsd-utils cp -b srcbin.lua www.img:/srcbin.lua
   ```

### Run it

```bash
python3 test/live/source-only.py http://HOST:PORT
```

The last line is `RESULT ok` or `RESULT FAILED n`, the exit code 0 or 1.

With a module built from sources that lack the change, the chunk loads and runs
in every case but `bin loadt`, where the mode refuses it.
