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
