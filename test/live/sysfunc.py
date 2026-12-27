#!/usr/bin/env python3
"""Live check for issue #76: os.cmd, os.herc, os.storage, os.execute and os.wtor
are disabled unless the server configuration enables them.

    sysfunc.py URL [--enabled] [--parallel N]

URL is http://host:port.  sysfunc.lua has to be in the document root on a
public route; README.md next to this file says how.

Without --enabled every call has to give nil and the message, also when the
request names the setting in a header or in its query.  With --enabled every
call has to give what the function itself gives.

--parallel sends N requests at once before the others, for the first requests
of a server that has just been started.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import concurrent.futures
import http.client
import sys
import urllib.parse

TIMEOUT = 300
NAMES = ('cmd', 'herc', 'storage', 'execute', 'wtor')
HOWS = ('os', 'require', 'registry', 'coroutine')
DISABLED = 'nil,disabled by the server configuration'
# what the functions give when they are enabled: (with argument, without)
ENABLED = {
    'cmd': ('number', 'number'),
    'herc': ('nil', 'nil'),
    'storage': ('string', 'string'),
    'execute': ('boolean', 'boolean'),
    # with a text it would wait for the operator, so that call is not made
    'wtor': ('skipped', 'nil'),
}

failures = []


def request(url, path, headers):
    """Return (status, body); status 0 for no answer."""
    parts = urllib.parse.urlsplit(url)
    conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                      timeout=TIMEOUT)
    try:
        conn.request('GET', path, headers=headers)
        r = conn.getresponse()
        return r.status, r.read().decode('latin-1')
    except (OSError, http.client.HTTPException) as e:
        return 0, str(e)
    finally:
        conn.close()


def expected(enabled):
    lines = []
    for how in HOWS + ('reload',):
        for name in NAMES:
            for i, arg in enumerate(('args', 'none')):
                want = ENABLED[name][i] if enabled else DISABLED
                lines.append((how, name, arg, want))
    return lines


def check(what, got, enabled):
    status, body = got
    lines = [tuple(x.split('\t')) for x in body.splitlines()]
    # the library cannot be had a second time: require() then fails
    if ('reload', 'refused') in lines:
        want = [x for x in expected(enabled) if x[0] != 'reload']
        want.append(('reload', 'refused'))
    else:
        want = expected(enabled)
    want.append(('end',))

    ok = status == 200 and lines == want
    print('%s  %-28s %d, %d lines' % ('ok  ' if ok else 'FAIL', what, status,
                                      len(lines)))
    if not ok:
        failures.append(what)
        if status != 200 or not lines:
            print('      %r' % body[:300])
        for line in lines:
            if line not in want:
                print('      got  %s' % ' '.join(line))


def main():
    ap = argparse.ArgumentParser(description='system functions of a script')
    ap.add_argument('url', help='http://host:port')
    ap.add_argument('--enabled', action='store_true')
    ap.add_argument('--parallel', type=int, default=0, metavar='N')
    args = ap.parse_args()

    if args.parallel:
        with concurrent.futures.ThreadPoolExecutor(args.parallel) as pool:
            got = list(pool.map(
                lambda _: request(args.url, '/sysfunc.lua', {}),
                range(args.parallel)))
        for n, answer in enumerate(got, 1):
            check('parallel %d' % n, answer, args.enabled)

    check('plain', request(args.url, '/sysfunc.lua', {}), args.enabled)
    check('header',
          request(args.url, '/sysfunc.lua', {'CGILUA_SYSFUNCS': 'YES',
                                             'Cgilua-Sysfuncs': 'YES'}),
          args.enabled)
    check('query',
          request(args.url, '/sysfunc.lua?CGILUA_SYSFUNCS=YES', {}),
          args.enabled)
    check('the request after them', request(args.url, '/sysfunc.lua', {}),
          args.enabled)

    if failures:
        print('RESULT FAILED %d' % len(failures))
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
