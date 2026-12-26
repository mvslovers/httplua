#!/usr/bin/env python3
"""Live check for issue #47: a script that fails is answered 500.

    script-error.py URL

URL is http://host:port.  scripterr.lua and scriptsyn.lua have to be in the
document root on a public route; README.md next to this file says how.

All requests go over one connection where the server keeps it open, and each
failing case is followed by a good one, so that a broken 500 answer shows in
the request after it.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import http.client
import sys
import urllib.parse

TIMEOUT = 60
FAILED = (500, b'500 script failed\n')
failures = []


class Server:
    def __init__(self, url):
        parts = urllib.parse.urlsplit(url)
        self.conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                               timeout=TIMEOUT)

    def request(self, path, method='GET'):
        """Return (status, content type, body); status 0 for no answer."""
        try:
            self.conn.request(method, path)
            r = self.conn.getresponse()
            return r.status, r.getheader('Content-Type'), r.read()
        except (OSError, http.client.HTTPException) as e:
            self.conn.close()
            return 0, None, str(e).encode()


def check(what, got, want_status, want_body):
    status, ctype, body = got
    ok = (status, body) == (want_status, want_body)
    if ok and status == FAILED[0]:
        ok = ctype == 'text/plain'
    print('%s  %-32s %d %r' % ('ok  ' if ok else 'FAIL', what, status, body))
    if not ok:
        failures.append(what)


def main():
    ap = argparse.ArgumentParser(description='HTTP status of a failing script')
    ap.add_argument('url', help='http://host:port')
    server = Server(ap.parse_args().url)

    def case(name, status, body):
        check(name, server.request('/scripterr.lua?case=' + name),
              status, body)

    def good():
        check('  the request after it',
              server.request('/scripterr.lua?case=ok'), 200, b'fine\n')

    check('syntax error', server.request('/scriptsyn.lua'), *FAILED)
    good()
    for name in ('error', 'nil', 'table', 'require', 'stderr', 'print',
                 'write', 'statusline', 'publish', 'gc', 'gcprint'):
        case(name, *FAILED)
        good()

    check('HEAD, syntax error',
          server.request('/scriptsyn.lua', 'HEAD'), 500, b'')
    good()

    # What the script has sent stays, and what it printed before follows.
    case('sent', 200, b'sent\nheld back\n')
    good()
    case('sentstatus', 201, b'sent\n')
    good()

    # Scripts without an error.
    case('ok', 200, b'fine\n')
    case('okstatus', 201, b'fine\n')
    check('quiet', server.request('/scripterr.lua?case=quiet'), 200,
          b'Well this is weird, that Lua script "/www/scripterr.lua" '
          b'didn\'t return any output.\n')

    if failures:
        print('RESULT FAILED %d' % len(failures))
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
