"""Tests of the games' HTTPS client against servers on this PC: python -I tests/https/test_client.py <client.exe>
(tools\\test_https.bat builds the client and runs this.) Needs openssl for the test certificates. The server notes every byte it gets after
the encryption is up, so "nothing was sent" is checked and not assumed."""
import os, socket, ssl, subprocess, sys, tempfile, threading, unittest

CLIENT = os.path.abspath(sys.argv.pop(1)) if len(sys.argv) > 1 else ""
KEY = "SECRETKEY123"


def certificate(folder, name, days="30"):
    cert, key = os.path.join(folder, name + ".crt"), os.path.join(folder, name + ".key")
    subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1", "-nodes", "-days", days,
                    "-subj", "/CN=" + name, "-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1", "-keyout", key, "-out", cert], check=True, capture_output=True)
    out = subprocess.run(["openssl", "x509", "-in", cert, "-noout", "-fingerprint", "-sha256"], check=True, capture_output=True, text=True).stdout
    return cert, key, out.strip().split("=")[1].replace(":", "")


class Server:
    """Answers one fixed thing over TLS (or without, plain=True) and keeps what it was sent."""

    def __init__(self, cert=None, port=0, answer=b'HTTP/1.1 200 OK\r\nContent-Length: 12\r\nConnection: close\r\n\r\n{"ok": true}', plain=False, tls=None):
        self.got, self.answer, self.plain = b"", answer, plain
        if not plain:
            self.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
            self.ctx.load_cert_chain(*cert[:2])
            if tls:
                self.ctx.minimum_version = ssl.TLSVersion.TLSv1_2
                self.ctx.maximum_version = tls
        self.sock = socket.create_server(("127.0.0.1", port))
        self.port = self.sock.getsockname()[1]
        self.open = True
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        while self.open:
            try:
                c, _ = self.sock.accept()
            except OSError:
                return
            try:
                c.settimeout(3)
                if not self.plain:
                    c = self.ctx.wrap_socket(c, server_side=True)
                data = b""
                while b"\r\n\r\n" not in data:
                    more = c.recv(4096)
                    if not more:
                        break
                    data += more
                    self.got += more
                if data:
                    c.sendall(self.answer)
            except OSError:
                pass
            finally:
                c.close()

    def close(self):
        self.open = False
        self.sock.close()


class ClientTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.certs = tempfile.TemporaryDirectory()
        cls.one, cls.two = certificate(cls.certs.name, "one"), certificate(cls.certs.name, "two")

    @classmethod
    def tearDownClass(cls):
        cls.certs.cleanup()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.trust = os.path.join(self.tmp.name, "servers.txt")
        self.servers = []

    def tearDown(self):
        for s in self.servers:
            s.close()
        self.tmp.cleanup()

    def server(self, *a, **k):
        s = Server(*a, **k)
        self.servers.append(s)
        return s

    def ask(self, typed, *more, key=KEY):
        out = subprocess.run([CLIENT, self.trust, typed, "GET", "/v1/health", key, "-", *more], capture_output=True, text=True, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr)
        return dict(line.split("=", 1) for line in out.stdout.splitlines() if "=" in line)

    def test_an_unknown_certificate_gets_nothing(self):
        s = self.server(self.one)
        r = self.ask("127.0.0.1:%d" % s.port)
        self.assertEqual((r["status"], r["unknown"], r["changed"]), ("0", self.one[2], "0"))
        self.assertEqual(s.got, b"")

    def test_accepted_once_then_remembered(self):
        s = self.server(self.one)
        self.assertEqual(self.ask("127.0.0.1:%d" % s.port, "accept")["status"], "200")
        self.assertIn(KEY.encode(), s.got)
        r = self.ask("127.0.0.1:%d" % s.port)                      # (a new process: it comes from the file)
        self.assertEqual((r["status"], r["body"]), ("200", '{"ok": true}'))

    def test_another_certificate_gets_nothing(self):
        s = self.server(self.one)
        self.ask("127.0.0.1:%d" % s.port, "accept")
        port = s.port
        s.close()
        with socket.socket() as knock:                             # (wakes the old server, so that its port is free)
            knock.settimeout(1)
            knock.connect_ex(("127.0.0.1", port))
        t = self.server(self.two, port=port)
        r = self.ask("127.0.0.1:%d" % port)
        self.assertEqual((r["status"], r["unknown"], r["changed"]), ("0", self.two[2], "1"))
        self.assertEqual(t.got, b"")

    def test_typed_fingerprint(self):
        s = self.server(self.one)
        grouped = " ".join(self.one[2][i:i + 4] for i in range(0, 64, 4)).lower()
        self.assertEqual(self.ask("127.0.0.1:%d#%s" % (s.port, grouped))["status"], "200")
        t = self.server(self.two)
        r = self.ask("127.0.0.1:%d#%s" % (t.port, self.one[2]))
        self.assertEqual((r["status"], r["changed"]), ("0", "1"))
        self.assertEqual(t.got, b"")

    def test_no_plain_http(self):
        s = self.server(plain=True)
        for typed in ("http://127.0.0.1:%d" % s.port, "HTTP://127.0.0.1:%d" % s.port):
            r = self.ask(typed)
            self.assertEqual(r["status"], "0"); self.assertIn("Plain HTTP", r["trouble"])
        self.assertEqual(s.got, b"")
        r = self.ask("127.0.0.1:%d" % s.port)                      # (HTTPS is tried, and only that)
        self.assertEqual(r["status"], "0")
        self.assertNotIn(KEY.encode(), s.got); self.assertNotIn(b"GET /", s.got)

    def test_addresses(self):
        for typed, base in (("Play.Example.com/", "https://play.example.com"), ("1.2.3.4", "https://1.2.3.4"), ("1.2.3.4:443", "https://1.2.3.4"), ("1.2.3.4#" + "ab" * 32, "https://1.2.3.4"),
                            ("nas.local:8444", "https://nas.local:8444"), ("", "")):
            self.assertEqual(self.base(typed), base)
        s = self.server(self.one)
        for print_ in ("zz", self.one[2][:-1], self.one[2] + "0", ""):   # (a mistyped fingerprint is said, never ignored)
            self.assertIn("fingerprint", self.ask("127.0.0.1:%d#%s" % (s.port, print_))["trouble"], print_)
        self.assertEqual(s.got, b"")
        for typed in ("ftp://1.2.3.4", "https://user@127.0.0.1", "https://127.0.0.1?x"):
            self.assertIn("Not a server", self.ask(typed)["trouble"], typed)

    def base(self, typed):
        out = subprocess.run([CLIENT, "base", typed], capture_output=True, text=True, timeout=60).stdout
        return dict(line.split("=", 1) for line in out.splitlines() if "=" in line)["base"]

    def test_redirections_are_not_followed(self):
        other = self.server(self.one)
        s = self.server(self.one, answer=b"HTTP/1.1 302 Found\r\nLocation: https://127.0.0.1:%d/x\r\nContent-Length: 0\r\nConnection: close\r\n\r\n" % other.port)
        r = self.ask("127.0.0.1:%d#%s" % (s.port, self.one[2]))
        self.assertEqual(r["status"], "302"); self.assertIn("https://127.0.0.1:%d" % other.port, r["trouble"])
        self.assertEqual(other.got, b"")

    def test_tls_1_2_only_server(self):
        s = self.server(self.one, tls=ssl.TLSVersion.TLSv1_2)
        self.assertEqual(self.ask("127.0.0.1:%d#%s" % (s.port, self.one[2]))["status"], "200")


if __name__ == "__main__":
    if not CLIENT:
        sys.exit(__doc__)
    unittest.main()
