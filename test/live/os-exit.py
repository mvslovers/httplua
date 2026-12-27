#!/usr/bin/env python3
"""Live check for issues #62 and #83: os.exit() ends the script, not the request.

    os-exit.py URL [--repeat N]

URL is http://host:port.  osexit.lua has to be in the document root on a
public route; README.md next to this file says how.

Every case is followed by a normal request, so that a broken answer shows in
the request after it.  --repeat sends the whole list N times.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import http.client
import sys
import urllib.parse

TIMEOUT = 60
FAILED = (500, b'500 script failed\n')
QUIET = (b'Well this is weird, that Lua script "/www/osexit.lua" '
         b'didn\'t return any output.\n')

CASES = (
    ('none', 200, b'kept\n'),
    ('true', 200, b'kept\n'),
    ('zero', 200, b'kept\n'),
    ('close', 200, b'kept\n'),
    ('statusline', 201, b'kept\n'),
    ('sent', 200, b'sent\nheld back\n'),
    ('quiet', 200, QUIET),
    ('pcall', 200, b'kept\n'),
    ('coroutine', 200, b'kept\n'),
    ('nested', 200, b'kept\n'),
    ('tbc', 200, b'kept\nclosed\n'),
    ('tbcco', 200, b'kept\n'),
    ('gcrun', 200, b'kept\n'),
    ('gcclose', 200, b'kept\n'),
    ('unwind', 200, b'kept\n'),
    ('unwinddeep', 200, b'kept\n'),
    ('unwindgc', 200, b'kept\n'),
    ('unwindtwo', 200, b'kept\nclosed\n'),
    ('unwindpcall', 200, b'kept\n'),
    ('false',) + FAILED,
    ('one',) + FAILED,
    ('minus',) + FAILED,
    ('falsepcall',) + FAILED,
    ('falseco',) + FAILED,
    ('falsesent', 200, b'sent\nheld back\n'),
    ('badarg',) + FAILED,
    ('unwindfalse',) + FAILED,
    ('unwindprint',) + FAILED,
)

failures = []


def request(url, case):
    """Return (status, body); status 0 for no answer."""
    parts = urllib.parse.urlsplit(url)
    conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                      timeout=TIMEOUT)
    try:
        conn.request('GET', '/osexit.lua?case=' + case)
        r = conn.getresponse()
        return r.status, r.read()
    except (OSError, http.client.HTTPException) as e:
        return 0, str(e).encode()
    finally:
        conn.close()


def check(url, what, case, status, body):
    got = request(url, case)
    ok = got == (status, body)
    print('%s  %-22s %d %r' % ('ok  ' if ok else 'FAIL', what, got[0], got[1]))
    if not ok:
        failures.append(what)


def main():
    ap = argparse.ArgumentParser(description='os.exit() in a script')
    ap.add_argument('url', help='http://host:port')
    ap.add_argument('--repeat', type=int, default=1, metavar='N')
    args = ap.parse_args()

    for _ in range(args.repeat):
        for case, status, body in CASES:
            check(args.url, case, case, status, body)
            check(args.url, '  the request after it', 'ok', 200, b'fine\n')

    if failures:
        print('RESULT FAILED %d' % len(failures))
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
