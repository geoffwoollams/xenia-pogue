#!/usr/bin/env python3
"""Web requests as games make them, to servers of its own that answer well, badly and not at all. Run by tests/run.sh, in a network of
its own."""
import os, shutil, socket, ssl, subprocess, sys, tempfile, threading, time

TEST = os.path.join(sys.argv[1], "xenia-pogue-web-test")
if not shutil.which("openssl"):
    sys.exit(77)
work = tempfile.TemporaryDirectory()
at = lambda name: os.path.join(work.name, name)


def openssl(*args):
    subprocess.run(["openssl", *args], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


# A root that is trusted, and servers' certificates from it: one for this name, one for another, one that has run out
openssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", at("root.key"), "-out", at("root.pem"), "-days", "2", "-subj", "/CN=root")
openssl("req", "-newkey", "rsa:2048", "-nodes", "-keyout", at("key"), "-out", at("csr"), "-subj", "/CN=server")
for name, host, days in (("good", "localhost", "2"), ("other", "elsewhere.test", "2"), ("old", "localhost", "0")):
    open(at("ext"), "w").write(f"subjectAltName=DNS:{host}\n")
    openssl("x509", "-req", "-in", at("csr"), "-CA", at("root.pem"), "-CAkey", at("root.key"), "-CAcreateserial", "-out", at(name),
            "-days", days, "-extfile", at("ext"))
openssl("req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", at("own.key"), "-out", at("own"), "-days", "2", "-subj", "/CN=localhost",
        "-addext", "subjectAltName=DNS:localhost")

time.sleep(1.1)  # (the one for no days has run out then)
requests = []
connections = 0


def answer(c):
    data = b""
    while b"\r\n\r\n" not in data:
        got = c.recv(4096)
        if not got:
            return
        data += got
        if not data[:1].isalpha():
            c.sendall(b"HTTP/1.1 400 Bad Request\r\n\r\n")
            return
    head, body = data.split(b"\r\n\r\n", 1)
    length = next((int(l.split(b":")[1]) for l in head.split(b"\r\n") if l.lower().startswith(b"content-length:")), 0)
    while len(body) < length:
        body += c.recv(4096)
    requests.append((head.decode(), body.decode()))
    verb, path = head.decode().split(" ")[:2]
    ok = b"HTTP/1.1 200 OK\r\n"
    port = c.getsockname()[1]
    if path == "/slow":
        time.sleep(3)
    elif path == "/length":
        c.sendall(b"HTTP/1.1 100 Continue\r\n\r\n" + ok + b"Content-Length: 11\r\n\r\nhello")
        time.sleep(0.05)
        c.sendall(b" there and more")
    elif path == "/chunks":
        for part in (ok + b"Transfer-Encoding: chunked\r\n\r\n5\r", b"\nhel", b"lo\r\n6;a=b\r\n there\r\n0\r\n\r\n"):
            c.sendall(part)
            time.sleep(0.02)
    elif path == "/close":
        c.sendall(ok + b"\r\nhello there")
    elif path == "/short":
        c.sendall(ok + b"Content-Length: 50\r\n\r\nhello")
    elif path == "/bad-chunk":
        c.sendall(ok + b"Transfer-Encoding: chunked\r\n\r\nzz\r\nhello\r\n")
    elif path == "/huge-chunk":
        c.sendall(ok + b"Transfer-Encoding: chunked\r\n\r\nfffffffffffffffffffff\r\nhello\r\n")
    elif path == "/two-lengths":
        c.sendall(ok + b"Content-Length: 5\r\nContent-Length: 6\r\n\r\nhello!")
    elif path == "/not-http":
        c.sendall(b"SSH-2.0-something\r\n\r\n")
    elif path == "/endless":
        try:
            while True:
                c.sendall(b"HTTP/1.1 200 OK\r\n" + b"A: " + b"b" * 4096 + b"\r\n")
        except OSError:
            pass
    elif path == "/again":
        c.sendall(b"HTTP/1.1 302 Found\r\nLocation: /length\r\nContent-Length: 0\r\n\r\n")
    elif path == "/keeps":
        c.sendall(b"HTTP/1.1 307 Moved\r\nLocation: echo\r\nContent-Length: 0\r\n\r\n")
    elif path == "/loop":
        c.sendall(b"HTTP/1.1 302 Found\r\nLocation: /loop\r\nContent-Length: 0\r\n\r\n")
    elif path == "/away":
        c.sendall(f"HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:{plain}/length\r\nContent-Length: 0\r\n\r\n".encode())
    elif path == "/file":
        c.sendall(b"HTTP/1.1 302 Found\r\nLocation: file:///etc/hostname\r\nContent-Length: 0\r\n\r\n")
    else:
        text = verb.encode() + b" " + body
        c.sendall(ok + b"Content-Length: %d\r\n\r\n" % len(text) + (b"" if verb == "HEAD" else text))


def serve(certificate=None, key="key"):
    listener = socket.create_server(("127.0.0.1", 0))
    context = None
    if certificate:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(at(certificate), at(key))

    def one(c):
        try:
            if context:
                c = context.wrap_socket(c, server_side=True)
            answer(c)
            if context:
                c.unwrap()
        except OSError:
            pass
        finally:
            c.close()

    def run():
        global connections
        while True:
            c = listener.accept()[0]
            connections += 1
            threading.Thread(target=one, args=(c,), daemon=True).start()
    threading.Thread(target=run, daemon=True).start()
    return listener.getsockname()[1]


plain, good, other, old, own = serve(), serve("good"), serve("other"), serve("old"), serve("own", "own.key")
closed = socket.create_server(("127.0.0.1", 0)).getsockname()[1]
failed = 0


def ask(expected, verb, scheme, port, path, *more, on="on", server="localhost", within=4):
    global failed
    begun = time.monotonic()
    env = {**os.environ, "SSL_CERT_FILE": at("root.pem")}
    ran = subprocess.run([TEST, on, verb, scheme, server, str(port), path, *more], env=env, capture_output=True, text=True, timeout=20)
    said = ran.stdout.strip()
    if ran.returncode or said != expected or time.monotonic() - begun > within:
        print(f"FAILED: {verb} {scheme} {path} {more}: {ran.returncode} {said!r}, not {expected!r}, {time.monotonic() - begun:.1f} s {ran.stderr[-300:]}")
        failed += 1


def check(good, what):
    global failed
    if not good:
        print("FAILED:", what, requests[-1] if requests else "")
        failed += 1


OK = "HTTP/1.1 200 OK\n"
# Turned off, nothing goes out
ask("send 12029", "GET", "http", plain, "/length", on="off")
ask("send 12029", "GET", "https", good, "/length", on="off")
check(connections == 0, "something went out while it was off")

for scheme, port in (("http", plain), ("https", good)):
    for path in ("/length", "/chunks", "/close"):
        ask(OK + "hello there", "GET", scheme, port, path)
    ask(OK + "POST a body in two", "POST", scheme, port, "/echo", "body=a body ", "more=in two")
    ask(OK.strip(), "HEAD", scheme, port, "/echo")
ask(OK + "GET", "GET", "http", plain, "/a b", "header=X-Own: 1", "header=Connection: Keep-Alive", "header=Content-Length: 99", "header=no header")
head = requests[-1][0]
check(head.startswith("GET /a%20b HTTP/1.1\r\n") and "X-Own: 1" in head and "User-Agent: a game" in head and f"Host: localhost:{plain}" in head
      and "Keep-Alive" not in head and "Content-Length" not in head and "no header" not in head, "the headers")
ask("send 12005", "GET", "http", plain, "/a\r\nX: y")

# Only servers that prove who they are
for port in (other, old, own):
    ask("send 12175", "GET", "https", port, "/length")
ask("send 12175", "GET", "https", plain, "/length")

# Redirects, as far as the game lets them go
ask("HTTP/1.1 302 Found", "GET", "http", plain, "/again")
ask(f"to http://localhost:{plain}/length\n" + OK + "hello there", "POST", "http", plain, "/again", "redirects=3", "body=x")
check(requests[-1][0].startswith("GET ") and not requests[-1][1], "a redirect that asks for another verb")
ask(f"to http://localhost:{plain}/echo\n" + OK + "POST x", "POST", "http", plain, "/keeps", "redirects=3", "body=x")
ask("response 12156", "POST", "http", plain, "/keeps", "redirects=3", "body=x", "more=y")
ask(f"to http://localhost:{plain}/loop\n" * 3 + "response 12156", "GET", "http", plain, "/loop", "redirects=3")
ask("HTTP/1.1 302 Found", "GET", "http", plain, "/file", "redirects=3", "policy=2")
for policy in (1, 3):
    ask("HTTP/1.1 302 Found", "GET", "https", good, "/away", "redirects=3", f"policy={policy}")
ask(f"to http://127.0.0.1:{plain}/length\n" + OK + "hello there", "GET", "https", good, "/away", "redirects=3", "policy=2",
    "header=Cookie: a", "header=X-Own: 1")
check("Cookie" not in requests[-1][0] and "X-Own" in requests[-1][0], "what another server is told")

# Answers that are damaged, late or never come
ask(OK + "read 12030", "GET", "http", plain, "/short")
ask(OK + "read 12152", "GET", "http", plain, "/bad-chunk")
ask(OK + "read 12152", "GET", "http", plain, "/huge-chunk")
for path in ("/two-lengths", "/not-http", "/endless"):
    ask("response 12152", "GET", "http", plain, path)
ask("response 12002", "GET", "http", plain, "/slow", "timeout=300", within=2)
ask("response 12017", "GET", "https", good, "/slow", "abort=300", within=2)
ask("send 12029", "GET", "http", closed, "/")
ask("send 12007", "GET", "http", plain, "/", server="nowhere.invalid", within=15)
sys.exit(1 if failed else 0)
