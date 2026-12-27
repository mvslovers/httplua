#!/usr/bin/env python3
"""Live check for issue #10: a script whose output does not fit into its
temporary data set is answered 500, not 200 with a part of it.

    output-full.py prepare DIR [--space P,S] [--unit UNIT]
    output-full.py run URL

prepare copies the source tree to DIR (new), where each temporary data set
gets P,S tracks (default 1,0) instead of 15,15 cylinders on a UNIT volume
(default 3380), and where ?noread=1 makes the STDOUT data set fail to open for
reading; build and deploy that copy.  run asks for /outfull.lua.  README.md next to this file says how to set
it up and what to look for on the console.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import http.client
import os
import shutil
import sys
import urllib.parse

TIMEOUT = 300
LOST = (500, b'500 script output incomplete\n')
MOST = 100000           # lines; more than any space prepare is meant for


def patch(path, old, new):
    with open(path) as f:
        text = f.read()
    if text.count(old) != 1:
        sys.exit('%s: expected %r once' % (path, old))
    with open(path, 'w') as f:
        f.write(text.replace(old, new))


def prepare(target, space, unit):
    here = os.path.dirname(os.path.abspath(__file__))
    top = os.path.dirname(os.path.dirname(here))
    shutil.copytree(top, target, ignore=shutil.ignore_patterns(
        '.git', '.mbt', 'build', 'dist'))
    source = os.path.join(target, 'src', 'httplua.c')
    patch(source, '__txspac(&txt99, "15,15");',
          '__txspac(&txt99, "%s");' % space)
    # one device type: how much a track holds decides where the output ends
    patch(source, '__txcyl(&txt99, NULL);',
          '__txtrk(&txt99, NULL);\n'
          '  if (!err)\n'
          '    err = __txunit(&txt99, "%s");' % unit)
    patch(source, 'fp = fopen(ddstdout, "r");',
          'fp = http_get_env(httpc, "QUERY_noread") ? NULL\n'
          '                                           '
          ': fopen(ddstdout, "r");')
    print('test copy in %s, UNIT=%s,SPACE=(TRK,(%s))' % (target, unit, space))
    return 0


def request(url, query):
    """Return (status, body); status 0 for no answer."""
    parts = urllib.parse.urlsplit(url)
    conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                      timeout=TIMEOUT)
    try:
        conn.request('GET', '/outfull.lua?' + query,
                     headers={'Connection': 'close'})
        r = conn.getresponse()
        return r.status, r.read()
    except (OSError, http.client.HTTPException) as e:
        return 0, str(e).encode()
    finally:
        conn.close()


def lines(n):
    return b''.join(b'%06d %s\n' % (i, b'x' * 92) for i in range(1, n + 1))


def short(got):
    status, body = got
    if len(body) <= 60:
        return '%d %r' % (status, body)
    return '%d, %d bytes, %d lines' % (status, len(body), body.count(b'\n'))


class Checks:
    def __init__(self, url):
        self.url = url
        self.failures = 0

    def check(self, what, query, want):
        got = request(self.url, query)
        ok = got == want
        print('%s  %-44s %s' % ('ok  ' if ok else 'FAIL', what, short(got)))
        if not ok:
            self.failures += 1

    def good(self):
        self.check('  the request after it', 'out=3', (200, lines(3)))


def run(url):
    t = Checks(url)
    t.check('ten lines', 'out=10', (200, lines(10)))

    # The largest output that comes back whole: double until it does not, then
    # halve.  Never much more than needed, a long output takes long.
    def whole(n):
        return request(url, 'out=%d' % n) == (200, lines(n))

    fits, over = 10, 20
    while over < MOST and whole(over):
        fits, over = over, 2 * over
    while over - fits > 1:
        n = (fits + over) // 2
        if whole(n):
            fits = n
        else:
            over = n
    print('the data set holds %d lines' % fits)
    if over >= MOST:
        print('FAIL everything fits: is this the prepared module?')
        print('RESULT FAILED %d' % (t.failures + 1))
        return 1

    t.check('%d lines, the most that fit' % fits, 'out=%d' % fits,
            (200, lines(fits)))
    for n, when in ((fits + 1, 'one too many'),
                    (fits + 20, '20 too many'),
                    (4 * fits, 'four times as many')):
        t.check('%d lines, %s' % (n, when), 'out=%d' % n, LOST)
        t.good()

    t.check('the same after http.print()', 'first=1&out=%d' % (4 * fits),
            (200, b'first\n'))
    t.good()
    t.check('fits, after http.print()', 'first=1&out=3',
            (200, b'first\n' + lines(3)))

    for n in (fits, fits + 1, 4 * fits):
        t.check('%d lines on stderr' % n, 'out=3&err=%d' % n,
                (200, lines(3)))
        t.good()

    t.check('STDOUT cannot be read back', 'out=3&noread=1', LOST)
    t.good()

    if t.failures:
        print('RESULT FAILED %d' % t.failures)
        return 1
    print('RESULT ok')
    return 0


def main():
    ap = argparse.ArgumentParser(description='script output that does not fit')
    sub = ap.add_subparsers(dest='what', required=True)
    p = sub.add_parser('prepare', help='make the test copy of the sources')
    p.add_argument('dir')
    p.add_argument('--space', default='1,0', help='tracks: primary,secondary')
    p.add_argument('--unit', default='3380', help='device type for both')
    r = sub.add_parser('run', help='ask the server with the test module')
    r.add_argument('url', help='http://host:port')
    args = ap.parse_args()
    if args.what == 'prepare':
        return prepare(args.dir, args.space, args.unit)
    return run(args.url)


if __name__ == '__main__':
    sys.exit(main())
