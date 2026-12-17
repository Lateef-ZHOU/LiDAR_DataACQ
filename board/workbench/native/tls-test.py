"""HTTPS + same-host WSS session acceptance, using only temporary credentials."""
import base64
from contextlib import closing
from hashlib import pbkdf2_hmac
import http.client
from http.cookies import SimpleCookie
import json
import os
from pathlib import Path
import secrets
import socket
import ssl
import subprocess
import sys
import tempfile
import time

import websocket


def ports(count):
    from contextlib import ExitStack
    with ExitStack() as stack:
        sockets = [stack.enter_context(socket.socket()) for _ in range(count)]
        for sock in sockets:
            sock.bind(("127.0.0.1", 0))
        return [sock.getsockname()[1] for sock in sockets]


def main(exe, http_root, public, cdl5_js, v5, meta, openssl):
    exe, http_root, public, cdl5_js, v5, meta, openssl = map(lambda p: str(Path(p).resolve()),
                                                               (exe, http_root, public, cdl5_js, v5, meta, openssl))
    os.environ.setdefault("NO_PROXY", "127.0.0.1")
    root, card = ports(2)
    with tempfile.TemporaryDirectory(dir=Path(exe).parent) as directory:
        work = Path(directory)
        cert, key, provision = (work / "cert.pem", work / "key.pem", work / "operator.txt")
        subprocess.run([openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                        "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1",
                        "-keyout", str(key), "-out", str(cert)],
                       cwd=directory, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        password = secrets.token_urlsafe(22)
        salt = secrets.token_bytes(32)
        digest = pbkdf2_hmac("sha256", password.encode(), salt, 600000)
        fd = os.open(provision, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "w", encoding="ascii", newline="\n") as file:
            file.write(f"lidar-basic-v1\nusername=fixture\niterations=600000\nsalt={salt.hex()}\nverifier={digest.hex()}\n")
        auth = "Basic " + base64.b64encode(f"fixture:{password}".encode()).decode()
        env = dict(os.environ, TEMP=directory, TMP=directory, TMPDIR=directory,
                   LIDAR_UI_BIND="127.0.0.1", LIDAR_UI_AUTHORITY="127.0.0.1",
                   LIDAR_UI_CERT=str(cert), LIDAR_UI_KEY=str(key), LIDAR_UI_OPERATORS=str(provision))
        proc = subprocess.Popen([exe, "--replay", http_root, public, cdl5_js,
                                 str(root), str(card), v5, meta], env=env, cwd=directory)
        context = ssl.create_default_context(cafile=str(cert))

        def fetch(port, path="/", headers=None):
            with closing(http.client.HTTPSConnection("127.0.0.1", port, context=context, timeout=3)) as conn:
                conn.request("GET", path, headers=headers or {})
                response = conn.getresponse()
                return response.status, response.getheaders(), response.read()

        def ws(port, route="/control", **opts):
            return websocket.create_connection(f"wss://127.0.0.1:{port}{route}", timeout=4,
                                               sslopt={"context": context}, **opts)

        try:
            for _ in range(60):
                if proc.poll() is not None:
                    raise RuntimeError(f"TLS fixture exited {proc.returncode}")
                try:
                    status, headers, _ = fetch(root)
                    assert status == 401 and any(k.lower() == "www-authenticate" for k, v in headers)
                    break
                except OSError:
                    time.sleep(.1)
            else:
                raise RuntimeError("TLS listener not ready")

            status, headers, page = fetch(root, headers={"Authorization": auth})
            assert status == 200 and b'data-native-ui="1"' in page
            values = dict((k.lower(), v) for k, v in headers)
            cookie = SimpleCookie(values["set-cookie"])["__Host-lidar_operator"]
            assert cookie["httponly"] and cookie["secure"] and cookie["samesite"] == "Strict"
            session = f"{cookie.key}={cookie.value}"
            assert fetch(card, "/main.js", {"Cookie": session})[0] == 200

            for port, route, opts, expected in [
                (root, "/control", {}, 401),
                (card, "/spectra", {}, 401),
                (root, "/control", {"cookie": session, "origin": "https://example.invalid"}, 403),
            ]:
                try:
                    with closing(ws(port, route, **opts)):
                        raise AssertionError("unauthorized upgrade succeeded")
                except websocket.WebSocketBadStatusException as error:
                    assert error.status_code == expected, error.status_code

            with closing(ws(card, cookie=session)) as client:
                client.send(json.dumps({"op":"getState","id":"tls-1","args":{}}))
                data = json.loads(client.recv())
                assert data["id"] == "tls-1" and data["body"]["phase"] == "idle", data

            wrong = "Basic " + base64.b64encode(b"fixture:invalid").decode()
            for _ in range(8):
                status = fetch(root, headers={"Authorization": wrong})[0]
                if status == 429:
                    break
                assert status == 401
            else:
                raise AssertionError("failed-auth limit was not applied")
            assert fetch(root, headers={"Cookie": session})[0] == 200
            print("HTTPS operator challenge, same-host Secure cookie, WSS Origin and rate-limit: PASS")
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    main(*sys.argv[1:])
