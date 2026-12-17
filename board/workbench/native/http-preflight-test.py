"""Trusted-source HTTP profile: no login and no mutating WS operations."""
from contextlib import closing, ExitStack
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


def main(exe, http_root, public, cdl5_js, v5, meta, mode="preflight"):
    assert mode in {"preflight", "control"}
    control = mode == "control"
    exe, http_root, public, cdl5_js, v5, meta = map(lambda p: str(Path(p).resolve()),
                                                     (exe, http_root, public, cdl5_js, v5, meta))
    os.environ.setdefault("NO_PROXY", "127.0.0.1")
    with ExitStack() as sockets:
        listeners = [sockets.enter_context(socket.socket()) for _ in range(6)]
        for listener in listeners:
            listener.bind(("127.0.0.1", 0))
        ports = [listener.getsockname()[1] for listener in listeners]
    with tempfile.TemporaryDirectory(dir=Path(exe).parent) as temp:
        directory = Path(temp)
        (directory / "data").mkdir()
        env = dict(os.environ, TEMP=temp, TMP=temp, TMPDIR=temp, LIDAR_UI_BIND="127.0.0.1",
                   LIDAR_UI_AUTHORITY="127.0.0.1", LIDAR_UI_HTTP_PREFLIGHT_PEER="127.0.0.1")
        for key in ("LIDAR_UI_CERT", "LIDAR_UI_KEY", "LIDAR_UI_OPERATORS"):
            env.pop(key, None)
        env.pop("LIDAR_UI_HTTP_CONTROL_PEER", None)
        env.pop("LIDAR_UI_HTTP_REDIRECT_PORT", None)
        if control:
            env["LIDAR_UI_HTTP_CONTROL_PEER"] = env.pop("LIDAR_UI_HTTP_PREFLIGHT_PEER")
            env["LIDAR_UI_HTTP_REDIRECT_PORT"] = str(ports[5])
        workbench, cdl, gimbal, temp_port, laser = map(str, ports[:5])
        proc = subprocess.Popen([exe, "--replay", http_root, public, cdl5_js, workbench, cdl,
                                 v5, meta, str(directory / "data"), gimbal, temp_port, laser],
                                env=env, cwd=temp)

        def get(port, *, peer="127.0.0.1", headers=None, path="/"):
            with closing(http.client.HTTPConnection("127.0.0.1", port, timeout=3,
                                                    source_address=(peer, 0))) as connection:
                connection.request("GET", path, headers=headers or {})
                response = connection.getresponse()
                return response.status, response.read()

        def ws(port, **opts):
            return websocket.create_connection(f"ws://127.0.0.1:{port}/control", timeout=3, **opts)

        try:
            for _ in range(60):
                if proc.poll() is not None:
                    raise RuntimeError(f"HTTP preflight exited: {proc.returncode}")
                try:
                    if get(ports[0])[0] == 200:
                        break
                except OSError:
                    time.sleep(.15)
            else:
                raise RuntimeError("HTTP preflight did not listen")
            assert get(ports[0], peer="127.0.0.2")[0] == 403
            assert get(ports[0], headers={"Host":"other.invalid"})[0] == 403

            if control:
                with closing(http.client.HTTPConnection("127.0.0.1", ports[5], timeout=3)) as r:
                    r.request("GET", "/task/cycle")
                    response = r.getresponse()
                    assert response.status == 307
                    assert response.getheader("Location") == f"http://127.0.0.1:{ports[0]}/task/cycle"
                assert get(ports[5], peer="127.0.0.2")[0] == 403
            for port, expect in zip(ports[:5], ["snapshot","state","controlState","snapshot","snapshot"]):
                status, html = get(port)
                assert status == 200 and b'data-native-ui="1"' in html
                with closing(ws(port)) as client:
                    client.send(json.dumps({"op":"getState","id":"read","args":{}}))
                    answer = json.loads(client.recv())
                    assert answer["id"] == "read" and answer["body"]["type"] == expect, answer
                    client.send(json.dumps({"op":"connect","id":"blocked","args":{"device":"cdl5"}}))
                    blocked = json.loads(client.recv())
                    assert blocked["id"] == "blocked", blocked
                    if control:
                        # This executable is offline replay, never the real device runtime.
                        assert blocked["body"]["type"] == ("accepted" if port == ports[0] else "error"), blocked
                    else:
                        assert blocked["body"]["code"] == "read_only_preflight", blocked
            try:
                with closing(ws(ports[0], origin="http://other.invalid")):
                    raise AssertionError("foreign Origin admitted")
            except websocket.WebSocketBadStatusException as denied:
                assert denied.status_code == 403, denied.status_code
            print(f"HTTP {mode}: five HTTP pages/WS, peer/Host/Origin and command policy PASS")
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    main(*sys.argv[1:])
