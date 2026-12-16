"""Offline Windows tray lifecycle tests; no Explorer UI, browser, or devices."""
import http.server
import socket
import subprocess
import sys
import threading
from pathlib import Path


def listener():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200 if self.path == "/ready" else 302 if self.path == "/redirect" else 503)
        if self.path == "/redirect":
            self.send_header("Location", "/ready")
        self.end_headers()


def server(port, argument, empty):
    if argument != 'literal "quote" and trailing \\' or empty != "":
        sys.exit(19)
    http.server.ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()


def launch(exe, port, runner, path="/ready", host="127.0.0.1"):
    args = [exe, "--check", "--ready", f"http://{host}:{port}{path}", "--", sys.executable, *runner]
    return subprocess.run(args, timeout=17).returncode


def verify(exe):
    port = listener()
    runner = [str(Path(__file__).resolve()), "server", str(port), 'literal "quote" and trailing \\', ""]
    assert launch(exe, port, runner) == 0
    # The fixture never handles EOF: successful exit must still release the runner's socket.
    with socket.socket() as sock:
        assert sock.connect_ex(("127.0.0.1", port)) != 0
    assert launch(exe, port, runner, host="localhost") == 2
    assert launch(exe, port, runner, path="/unavailable") == 3
    assert launch(exe, port, runner, path="/redirect") == 3
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler) as unrelated:
        thread = threading.Thread(target=unrelated.serve_forever)
        thread.start()
        try:
            assert launch(exe, unrelated.server_port, ["-c", "import time; time.sleep(3)"]) == 3
        finally:
            unrelated.shutdown()
            thread.join()
    print("PASS: HTTP status, redirect refusal, listener ownership, literal argv, cleanup, loopback validation")


if __name__ == "__main__":
    if sys.argv[1] == "server":
        server(int(sys.argv[2]), *sys.argv[3:])
    else:
        verify(str(Path(sys.argv[1]).resolve()))
