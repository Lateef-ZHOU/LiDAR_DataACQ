"""Offline integration check for the real temperature residence, no serial device."""
from contextlib import closing
import http.client
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

import websocket


def fetch(port, path):
    conn = http.client.HTTPConnection("127.0.0.1", port, timeout=2)
    try:
        conn.request("GET", path)
        res = conn.getresponse()
        if res.status != 200:
            raise RuntimeError(f"{path}: HTTP {res.status}")
        return res.read().decode("utf-8")
    finally:
        conn.close()


def main(executable, assets):
    os.environ.setdefault("NO_PROXY", "127.0.0.1")
    with socket.socket() as bind:
        bind.bind(("127.0.0.1", 0))
        port = bind.getsockname()[1]

    with tempfile.TemporaryDirectory(dir=Path(executable).resolve().parent) as directory:
        proc = subprocess.Popen(
            [str(Path(executable).resolve()), "--offline", str(port), str(Path(assets).resolve())],
            cwd=directory,
            env={**os.environ, "TEMP": directory, "TMP": directory, "TMPDIR": directory},
        )
        try:
            for _ in range(80):
                if proc.poll() is not None:
                    raise RuntimeError(f"native temperature process exited: {proc.returncode}")
                try:
                    page = fetch(port, "/")
                    break
                except OSError:
                    time.sleep(0.1)
            else:
                raise RuntimeError("native temperature listener not ready")
            assert 'data-native-ui="1"' in page
            assert "getState" in fetch(port, "/app.js")
            for asset in ("/trend.js", "/style.css"):
                assert fetch(port, asset)

            with closing(websocket.create_connection(f"ws://127.0.0.1:{port}/control", timeout=2)) as ws:
                ws.send(json.dumps({"op": "getState", "id": "initial", "args": {}}))
                result = json.loads(ws.recv())
                assert result["type"] == "reply" and result["id"] == "initial", result
                assert result["body"]["phase"] == "offline" and result["body"]["reports"] == {}, result
                ws.send(json.dumps({"op": "set", "id": "write", "args": {}}))
                result = json.loads(ws.recv())
                assert result["body"]["code"] == "unknown_op", result

            print("temperature: actual HTML/assets, on-demand state, read-only pilot OK")
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    main(*sys.argv[1:])
