#!/usr/bin/env python3
"""Live check for issue #43: a script uses UFS as the user of its request.

HTTPLUA works on the UFS session HTTPD gives it, and UFSD checks every open
against the user of that session.  This check sends ufsuser.lua requests
without a login, as the owner of a file and as another user.

    ufs-user.py URL [--private open]

URL is http://host:port.  The two logins come from the environment, each as
USER:PASSWORD:

    HTTPLUA_TEST_OWNER   the user who ran TSTUFSPM and so owns the files
    HTTPLUA_TEST_OTHER   any other user, without special rights in UFS

What has to be in place is in README.md next to this file.  Run against a
throwaway system only.

Checks:
  - priv.lua (mode 0600): the owner reads it with loadfile() and io.open() and
    writes it with io.open(path, "w").  The other user and a request without a
    login are refused all three, and after each refused write the owner still
    reads the old content.
  - open.lua (mode 0666): all three may do everything.  So a refusal above
    comes from the mode of the file and not from something else.

--private open runs the first group on open.lua.  That has to FAIL and shows
that the check notices a file that is open to everybody.

The last line is 'RESULT ok' or 'RESULT FAILED n'; the exit code is 0 or 1.
"""
import argparse
import base64
import os
import secrets
import sys
import urllib.error
import urllib.request

TIMEOUT = 60
DENIED = 'permission denied'
failures = []


def check(ok, what, got):
    print('%s  %s' % ('ok  ' if ok else 'FAIL', what))
    if not ok:
        print('      got: %r' % (got,))
        failures.append(what)


class Client:
    """One user of the server; without a login it calls the public script."""

    def __init__(self, url, name, login=None):
        self.name = name
        self.base = url + ('/ufsuser.lua' if login else '/ufsuser.pub.lua')
        self.headers = {}
        if login:
            self.headers['Authorization'] = (
                'Basic ' + base64.b64encode(login.encode()).decode())

    def get(self, query):
        """Return (status, body); status 0 when there is no answer."""
        req = urllib.request.Request(self.base + '?' + query,
                                     headers=self.headers)
        try:
            with urllib.request.urlopen(req, timeout=TIMEOUT) as r:
                return r.status, r.read().decode('latin-1')
        except urllib.error.HTTPError as e:
            return e.code, e.read().decode('latin-1')
        except OSError as e:
            return 0, str(e)

    def ask(self, query):
        """Return {'open': ('ok', text), ...}, or {} for a broken answer."""
        status, body = self.get(query)
        lines = body.rstrip('\n').split('\n')
        if status != 200 or lines[-1] != 'end':
            print('      %s: status %d, body %r' % (self.name, status, body))
            return {}
        answer = {}
        for line in lines[:-1]:
            word = line.split(' ', 2)
            if len(word) == 3:
                answer[word[0]] = (word[1], word[2])
        return answer

    def read(self, name):
        a = self.ask('op=read&file=' + name)
        return a.get('loadfile'), a.get('open')

    def write(self, name, token):
        return self.ask('op=write&file=%s&token=%s' % (name, token)).get('write')


def may_read(client, name, token, what):
    got = client.read(name)
    check(got == (('ok', token), ('ok', 'return "%s"' % token)), what, got)


def may_write(client, name, token, what):
    got = client.write(name, token)
    check(got == ('ok', token), what, got)


def is_private(owner, strangers, name):
    token = secrets.token_hex(8)
    may_write(owner, name, token, '%s: the owner writes' % name)
    may_read(owner, name, token, '%s: the owner reads it back' % name)
    for who in strangers:
        load, opened = who.read(name)
        check(load is not None and load[0] == 'refused',
              '%s: %s is refused loadfile()' % (name, who.name), load)
        check(opened is not None and opened[0] == 'refused'
              and DENIED in opened[1],
              '%s: %s is refused io.open()' % (name, who.name), opened)
        got = who.write(name, secrets.token_hex(8))
        check(got is not None and got[0] == 'refused' and DENIED in got[1],
              '%s: %s is refused io.open("w")' % (name, who.name), got)
        may_read(owner, name, token,
                 '%s: unchanged after %s tried to write' % (name, who.name))
    token = secrets.token_hex(8)
    may_write(owner, name, token, '%s: the owner still writes' % name)
    may_read(owner, name, token, '%s: the owner reads the new content' % name)


def is_open(clients, name):
    for who in clients:
        token = secrets.token_hex(8)
        may_write(who, name, token, '%s: %s writes' % (name, who.name))
        for reader in clients:
            may_read(reader, name, token,
                     '%s: %s reads it' % (name, reader.name))


def login(variable):
    value = os.environ.get(variable, '')
    if ':' not in value:
        sys.exit('%s is not set to USER:PASSWORD' % variable)
    return value


def main():
    ap = argparse.ArgumentParser(description='UFS access of a Lua script '
                                 'as the user of the request')
    ap.add_argument('url', help='http://host:port')
    ap.add_argument('--private', choices=('priv', 'open'), default='priv',
                    help='file the refusals are checked on; "open" has to fail')
    args = ap.parse_args()
    url = args.url.rstrip('/')

    owner_login = login('HTTPLUA_TEST_OWNER')
    other_login = login('HTTPLUA_TEST_OTHER')
    if owner_login.split(':')[0].upper() == other_login.split(':')[0].upper():
        sys.exit('owner and other user are the same')
    owner = Client(url, 'the owner', owner_login)
    other = Client(url, 'the other user', other_login)
    nobody = Client(url, 'a request without a login')

    # The route has to check the password, or nobody below is who they claim.
    wrong = Client(url, 'wrong password', other_login + 'x')
    status = wrong.get('op=read&file=priv')[0]
    check(status == 401, 'ufsuser.lua refuses a wrong password', status)

    is_private(owner, (nobody, other), args.private)
    is_open((owner, other, nobody), 'open')

    if failures:
        print('RESULT FAILED %d' % len(failures))
        return 1
    print('RESULT ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
