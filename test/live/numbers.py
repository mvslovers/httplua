#!/usr/bin/env python3
"""Live check for issue #70: a script prints its numbers right.

    numbers.py URL

URL is http://host:port.  numbers.lua has to be in the document root on a
public route; README.md next to this file says how.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import http.client
import sys
import urllib.parse

TIMEOUT = 60
EXPECTED = (('2 ^ 10', '1024.0'), ('10000000000 // 7', '1428571428.0'))


def main():
    ap = argparse.ArgumentParser(description='numbers printed by a script')
    ap.add_argument('url', help='http://host:port')
    parts = urllib.parse.urlsplit(ap.parse_args().url)
    conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                      timeout=TIMEOUT)
    try:
        conn.request('GET', '/numbers.lua')
        r = conn.getresponse()
        status, lines = r.status, r.read().decode('latin-1').split('\n')
    except (OSError, http.client.HTTPException) as e:
        status, lines = 0, [str(e)]
    finally:
        conn.close()

    failed = 0
    for i, (expression, want) in enumerate(EXPECTED):
        got = lines[i] if status == 200 and i < len(lines) else None
        ok = got == want
        print('%s  %-20s %s' % ('ok  ' if ok else 'FAIL', expression,
                                got if got is not None else
                                'status %d %s' % (status, lines[0])))
        failed += not ok

    if failed:
        print('RESULT FAILED %d' % failed)
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
