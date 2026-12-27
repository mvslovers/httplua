#!/usr/bin/env python3
"""Live check for issue #58: concurrent requests that use a temporary file each
get their own content back.

    tmpfiles.py URL [URL ...] [--count N] [--parallel P] [--timeout S]
                [--how tmpfile,tmpname] [--lines N] [--spin N]

URL is http://host:port.  With several URLs the requests go to the servers in
turn.  tmpfiles.lua has to be in the document root of each on a public route;
README.md next to this file says how.

Every request has a connection and an ID of its own, and every line of its
answer is compared with what that ID has to get back.  An answer that is not
complete within --timeout seconds counts as no answer.  After a run each server
is asked once more.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import concurrent.futures
import http.client
import sys
import time
import urllib.parse
import uuid

SHOWN = 5               # wrong answers printed per run


def request(url, how, ident, args):
    """Return (kind of answer, seconds, what was received)."""
    parts = urllib.parse.urlsplit(url)
    conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                      timeout=args.timeout)
    path = '/tmpfiles.lua?HOW=%s&ID=%s&LINES=%d&SPIN=%d' % (
        how, ident, args.lines, args.spin)
    start = time.monotonic()
    try:
        conn.request('GET', path, headers={'Connection': 'close'})
        r = conn.getresponse()
        status, body = r.status, r.read()
    except (OSError, http.client.HTTPException) as e:
        return 'no answer', time.monotonic() - start, repr(e).encode()
    finally:
        conn.close()
    seconds = time.monotonic() - start
    # the socket timeout above is per read; the limit is for the whole answer
    if seconds > args.timeout:
        return 'no answer', seconds, b'answered too late: ' + body
    want = ''.join('id=%s line=%d\n' % (ident, k)
                   for k in range(1, args.lines + 1)) + 'END %s\n' % ident
    if status == 503:
        kind = '503'
    elif status != 200:
        kind = 'other status'
    elif body != want.encode():
        kind = 'wrong content'
    else:
        kind = 'right'
    return kind, seconds, body


def run(how, args):
    """One run of args.count requests.  Return the number of failures."""
    def one(i):
        ident = 'R%05d%s' % (i, uuid.uuid4().hex[:6].upper())
        return (ident,) + request(args.url[i % len(args.url)], how, ident,
                                  args)

    start = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(args.parallel) as pool:
        results = list(pool.map(one, range(args.count)))
    total = time.monotonic() - start

    count = dict.fromkeys(('right', '503', 'no answer', 'wrong content',
                           'other status'), 0)
    shown = 0
    for ident, kind, seconds, body in results:
        count[kind] += 1
        if kind != 'right' and shown < SHOWN:
            shown += 1
            print('  %s %s after %.0f s: %r' % (kind, ident, seconds,
                                                body[:120]))
    print('%s: %d requests, %d in parallel, %d server(s), %.0f s'
          % (how, args.count, args.parallel, len(args.url), total))
    print('  ' + ', '.join('%s %d' % item for item in count.items()))
    print('  longest answer %.1f s'
          % max(seconds for _, _, seconds, _ in results))

    failed = args.count - count['right']
    for url in args.url:
        ident = 'AFTER' + uuid.uuid4().hex[:6].upper()
        kind, seconds, body = request(url, how, ident, args)
        print('  afterwards %s: %s' % (url, kind))
        if kind != 'right':
            failed += 1
    return failed


def main():
    ap = argparse.ArgumentParser(
        description='temporary files of concurrent requests')
    ap.add_argument('url', nargs='+', help='http://host:port')
    ap.add_argument('--count', type=int, default=200,
                    help='requests per run (200)')
    ap.add_argument('--parallel', type=int, default=12,
                    help='requests at a time (12)')
    ap.add_argument('--timeout', type=float, default=600,
                    help='seconds a whole answer may take (600)')
    ap.add_argument('--how', default='tmpfile,tmpname',
                    help='runs to make, in this order (tmpfile,tmpname)')
    ap.add_argument('--lines', type=int, default=40,
                    help='lines each script writes (40)')
    ap.add_argument('--spin', type=int, default=0,
                    help='loop count between writing and reading (0)')
    args = ap.parse_args()
    hows = args.how.split(',')
    if set(hows) - {'tmpfile', 'tmpname'}:
        ap.error('--how takes tmpfile and tmpname')

    failed = sum(run(how, args) for how in hows)
    if failed:
        print('RESULT FAILED %d' % failed)
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
