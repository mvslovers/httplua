#!/usr/bin/env python3
"""Live check for issue #6: a request that gets no memory for Lua is answered
500, without an abend.

    alloc-fail.py prepare DIR
    alloc-fail.py run URL

prepare copies the source tree to DIR (new) and hooks failalloc.c.in into the
allocator there; build and deploy that copy.  run asks for /allocfail.lua with
?fail=1, 2, 3, ... so that every request for memory Lua makes, from creating
the state to the end of the script, is the first one refused once.  README.md
next to this file says how to set it up.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import http.client
import os
import shutil
import sys
import urllib.parse

TIMEOUT = 120
GOOD = (200, b'fine\n')
NOT_STARTED = (500, b'500 script not started\n')
FAILED = (500, b'500 script failed\n')
# This many good answers in a row: N is past what a request asks for.  One is
# not enough, Lua goes on when growing its string table is refused.
ENOUGH = 10


def patch(path, old, new):
    with open(path) as f:
        text = f.read()
    if text.count(old) != 1:
        sys.exit('%s: expected %r once' % (path, old))
    with open(path, 'w') as f:
        f.write(text.replace(old, new))


def prepare(target):
    here = os.path.dirname(os.path.abspath(__file__))
    top = os.path.dirname(os.path.dirname(here))
    shutil.copytree(top, target, ignore=shutil.ignore_patterns(
        '.git', '.mbt', 'build', 'dist'))
    # .in: mbt takes every .c below test/ for a test of its own
    for name in ('failalloc.c', 'failalloc.h'):
        shutil.copy(os.path.join(here, name + '.in'),
                    os.path.join(target, 'src', name))
    lauxlib = os.path.join(target, 'src', 'lauxlib.c')
    patch(lauxlib, '    return realloc(ptr, nsize);\n',
          '    return farefuse(ud, ptr, osize, nsize)\n'
          '               ? NULL : realloc(ptr, nsize);\n')
    patch(lauxlib, 'lua_newstate(l_alloc, NULL)',
          'lua_newstate(l_alloc, fanew())')
    patch(lauxlib, 'static void *l_alloc (',
          '#include "failalloc.h"\n\nstatic void *l_alloc (')
    print('test copy in %s' % target)
    return 0


def request(url, path):
    """Return (status, body); status 0 for no answer."""
    parts = urllib.parse.urlsplit(url)
    conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                      timeout=TIMEOUT)
    try:
        conn.request('GET', path, headers={'Connection': 'close'})
        r = conn.getresponse()
        return r.status, r.read()
    except (OSError, http.client.HTTPException) as e:
        return 0, str(e).encode()
    finally:
        conn.close()


def run(url, only, limit):
    failures = 0
    good = 0
    counts = {GOOD: 0, NOT_STARTED: 0, FAILED: 0}
    last = None
    first = 0

    def report(upto):
        if last is not None:
            print('fail=%d..%d  %d %r' % (first, upto, last[0], last[1]),
                  flush=True)

    for n in only or range(1, limit + 1):
        got = request(url, '/allocfail.lua?fail=%d' % n)
        if got != last:
            report(n - 1)
            last, first = got, n
        if got in counts:
            counts[got] += 1
        else:
            failures += 1
        after = request(url, '/allocfail.lua')
        if after != GOOD:
            failures += 1
            report(n)
            print('FAIL the request after fail=%d: %d %r' % ((n,) + after))
            last = None
            break
        if n % 100 == 0:
            print('... fail=%d' % n, flush=True)
        good = good + 1 if got == GOOD else 0
        if not only and good == ENOUGH:
            break
    else:
        if not only:
            failures += 1
            print('FAIL still refusing at fail=%d' % limit)
    report(n)

    print('not started: %d, script failed: %d, served: %d' %
          (counts[NOT_STARTED], counts[FAILED], counts[GOOD]))
    if not only and not (counts[NOT_STARTED] and counts[FAILED]):
        failures += 1
        print('FAIL nothing was refused: is this the prepared module?')
    if failures:
        print('RESULT FAILED %d' % failures)
        return 1
    print('RESULT ok')
    return 0


def main():
    ap = argparse.ArgumentParser(description='Lua without memory')
    sub = ap.add_subparsers(dest='what', required=True)
    p = sub.add_parser('prepare', help='make the test copy of the sources')
    p.add_argument('dir')
    r = sub.add_parser('run', help='ask the server with the test module')
    r.add_argument('url', help='http://host:port')
    r.add_argument('--only', help='these N only, comma separated')
    r.add_argument('--limit', type=int, default=3000, help='highest N')
    args = ap.parse_args()
    if args.what == 'prepare':
        return prepare(args.dir)
    only = [int(n) for n in args.only.split(',')] if args.only else None
    return run(args.url, only, args.limit)


if __name__ == '__main__':
    sys.exit(main())
