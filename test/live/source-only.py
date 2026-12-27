#!/usr/bin/env python3
"""Live check for issue #85: HTTPLUA loads Lua source only.

    source-only.py URL --make DIR
    source-only.py URL

URL is http://host:port.  srconly.lua and srctext.lua have to be in the
document root on a public route; --make writes srcbin.lua, the precompiled
form of srctext.lua, which belongs next to them.  README.md next to this file
says how.

Every way of loading is tried with a precompiled chunk, which has to be
refused, and with source, which has to load.  Each case is followed by a
request for the source script, so that a server or a module that did not
survive the case shows there.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import http.client
import os
import sys
import urllib.parse

TIMEOUT = 60
REFUSED = 'precompiled chunk refused, only Lua source is loaded'
failures = []


class Server:
    def __init__(self, url):
        parts = urllib.parse.urlsplit(url)
        self.conn = http.client.HTTPConnection(parts.hostname, parts.port,
                                               timeout=TIMEOUT)

    def request(self, path):
        """Return (status, body); status 0 for no answer."""
        try:
            self.conn.request('GET', path)
            r = self.conn.getresponse()
            return r.status, r.read()
        except (OSError, http.client.HTTPException) as e:
            self.conn.close()
            return 0, str(e).encode()


def check(what, got, status, body):
    ok = got == (status, body.encode())
    print('%s  %-32s %d %r' % ('ok  ' if ok else 'FAIL', what, got[0], got[1]))
    if not ok:
        failures.append(what)


def make(server, directory):
    status, body = server.request('/srconly.lua?case=dump')
    if status != 200:
        sys.exit('no chunk: %d %r' % (status, body))
    chunk = bytes.fromhex(body.decode().strip())
    name = os.path.join(directory, 'srcbin.lua')
    with open(name, 'wb') as out:
        out.write(chunk)
    print('%s: %d bytes' % (name, len(chunk)))
    return 0


def main():
    ap = argparse.ArgumentParser(description='HTTPLUA loads source only')
    ap.add_argument('url', help='http://host:port')
    ap.add_argument('--make', metavar='DIR',
                    help='write srcbin.lua into DIR and do nothing else')
    args = ap.parse_args()
    server = Server(args.url)
    if args.make:
        return make(server, args.make)

    def good():
        check('  the request after it', server.request('/srctext.lua'),
              200, 'ran\n')

    def case(kind, name, *lines):
        check('%s %s' % (kind, name),
              server.request('/srconly.lua?case=%s&kind=%s' % (name, kind)),
              200, ''.join(line + '\n' for line in lines + ('went on',)))
        good()

    def refused(chunkname):
        return 'refused: %s: %s' % (chunkname, REFUSED)

    # The script the request names.
    check('bin script', server.request('/srcbin.lua'),
          500, '500 script failed\n')
    good()
    good()

    case('bin', 'load', refused('binary string'))
    case('bin', 'loadb', refused('mode-b'))
    case('bin', 'loadbt', refused('mode-bt'))
    case('bin', 'loadt', "refused: attempt to load a binary chunk (mode is 't')")
    case('bin', 'reader', refused('(load)'))
    case('bin', 'xpcall', 'handler 0', refused('xpcall'))
    for name in ('loadfile', 'loadfileb', 'loadfilebt', 'dofile'):
        case('bin', name, refused('/www/srcbin.lua'))
    case('bin', 'require',
         "refused: error loading module 'srcbin' from file '/www/srcbin.lua':",
         '\t/www/srcbin.lua: ' + REFUSED)

    for name in ('load', 'loadbt', 'loadt', 'reader'):
        case('text', name, 'loaded value')
    case('text', 'loadb',
         "refused: attempt to load a text chunk (mode is 'b')")
    case('text', 'xpcall', 'handler 0', 'loaded value')
    for name in ('loadfile', 'loadfilebt', 'dofile', 'require'):
        case('text', name, 'ran', 'loaded value')
    case('text', 'loadfileb',
         "refused: attempt to load a text chunk (mode is 'b')")

    if failures:
        print('RESULT FAILED %d' % len(failures))
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
