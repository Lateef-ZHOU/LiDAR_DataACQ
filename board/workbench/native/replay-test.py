"""Run the actual native pages and socket routes with an already recorded V5/CDSP pair."""
from contextlib import closing, ExitStack
from hashlib import sha256
import http.client
import json
import os
from pathlib import Path
import socket
import struct
import subprocess
import sys
import tempfile
import time

import websocket


def get(port, path):
    with closing(http.client.HTTPConnection("127.0.0.1", port, timeout=2)) as connection:
        connection.request("GET", path)
        response = connection.getresponse()
        assert response.status == 200, (path, response.status)
        return response.getheader("Content-Type"), response.read()


def connect(port, route):
    return websocket.create_connection(f"ws://127.0.0.1:{port}{route}", timeout=3)


def ask(client, request_id, op, args=None):
    client.send(json.dumps({"id": request_id, "op": op, "args": args or {}}))
    for _ in range(16):
        message = json.loads(client.recv())
        if message.get("type") == "reply" and message["id"] == request_id:
            return message["body"]
    raise AssertionError("No targeted reply for " + request_id)


def exact(actual, expected):
    assert len(actual) == len(expected), (len(actual), len(expected))
    if actual != expected:
        offset = next(i for i, (a, b) in enumerate(zip(actual, expected)) if a != b)
        raise AssertionError(f"mismatch at byte {offset}: {actual[offset]} != {expected[offset]}")
    return sha256(actual).hexdigest()


def main(exe, installed_http, public, cdl5_js, raw, metadata, reference):
    exe, installed_http, public, cdl5_js, raw, metadata, reference = (
        str(Path(arg).resolve()) for arg in (exe, installed_http, public, cdl5_js, raw, metadata, reference)
    )
    want = Path(reference).read_bytes()
    capture = Path(raw).read_bytes()
    assert len(capture) == 1843232 and len(want) == 921664
    recorded = json.loads(Path(metadata).read_text(encoding="utf-8"))
    assert sha256(capture).hexdigest() == recorded["v5_sha256"]
    assert sha256(want).hexdigest() == recorded["cdsp_sha256"]
    os.environ.setdefault("NO_PROXY", "127.0.0.1")
    with ExitStack() as held:
        listeners = [held.enter_context(socket.socket()) for _ in range(5)]
        for listener in listeners:
            listener.bind(("127.0.0.1", 0))
        total, cdl5, gimbal, thermal, optics = [listener.getsockname()[1] for listener in listeners]
    with tempfile.TemporaryDirectory(dir=Path(exe).parent) as tmp:
        encoded = Path(tmp, "from-file.cdsp")
        subprocess.run([exe, "--encode", raw, metadata, str(encoded)], check=True)
        print("encoder file:", exact(encoded.read_bytes(), want), flush=True)
        storage = Path(tmp, "recordings")
        storage.mkdir()
        child = storage / "受控目录"
        child.mkdir()
        proc = subprocess.Popen([exe, "--replay", installed_http, public, cdl5_js,
                                 str(total), str(cdl5), raw, metadata, str(storage),
                                 str(gimbal), str(thermal), str(optics)], cwd=tmp,
                                env={**os.environ, "TEMP": tmp, "TMP": tmp, "TMPDIR": tmp})
        try:
            for _ in range(80):
                if proc.poll() is not None:
                    raise RuntimeError(f"replay process exited: {proc.returncode}")
                try:
                    assert b'data-native-ui="1"' in get(total, "/")[1]
                    break
                except OSError:
                    time.sleep(0.1)
            else:
                raise RuntimeError("replay not listening")
            expected_icon = (Path(public) / "favicon.ico").read_bytes()
            for port in (total, cdl5, gimbal, thermal, optics):
                assert b"/favicon.ico?v=qml-332" in get(port, "/")[1]
                assert get(port, "/favicon.ico?v=qml-332") == ("image/x-icon", expected_icon)
            for name in ("fixed", "cycle", "snake"):
                assert b"/favicon.ico?v=qml-332" in get(total, "/task/" + name)[1]
            assert b"getState" in get(total, "/workbench.js")[1]
            assert b"getTask" in get(total, "/task.js")[1]
            assert b"task-gimbal" in get(total, "/task/fixed")[1]
            assert b"getState" in get(cdl5, "/main.js")[1]
            assert b"getState" in get(gimbal, "/gimbal.js")[1]
            assert b"getState" in get(thermal, "/app.js")[1]
            assert b"getState" in get(optics, "/laser.js")[1]
            for port in (gimbal, thermal, optics):
                assert b'data-native-ui="1"' in get(port, "/")[1]
                assert get(port, "/trend.js")[1]
            assert get(cdl5, "/build/cdl5.wasm")[0] == "application/wasm"
            assert get(cdl5, "/build/cdl5.wasm")[1].startswith(b"\x00asm")
            with closing(connect(total, "/control")) as root, closing(connect(gimbal, "/control")) as motion, \
                 closing(connect(gimbal, "/control")) as unrelated, closing(connect(thermal, "/control")) as temp, \
                 closing(connect(optics, "/control")) as laser:
                root_state = ask(root, "all", "getState")
                assert {d["id"] for d in root_state["devices"]} == {"cdl5", "gimbal", "temperature", "laser"}
                assert ask(motion, "1", "getState")["type"] == "controlState"
                assert ask(temp, "1", "getState")["state"]["phase"] == "offline"
                assert ask(laser, "1", "getState")["state"]["phase"] == "offline"
                assert ask(temp, "2", "set", {"parameter": "TCADJTEMP", "value": 27})["type"] == "error"
                assert ask(root, "connect-t", "connect", {"device": "temperature"})["type"] == "error"
                for client, name in ((temp, "temperature"), (laser, "laser")):
                    opts = ask(client, "list", "enumerateConnections")
                    assert set(opts) == {"type", "options"} and opts["options"][0]["id"] == "fixture-" + name
                    assert ask(client, "refresh", "enumerateConnections") == opts
                    assert ask(client, "invalid", "connect")["type"] == "error"
                assert ask(temp, "connect-t", "connect", {"resource": "fixture-temperature"})["type"] == "accepted"
                assert ask(laser, "connect-l", "connect", {"resource": "fixture-laser"})["type"] == "accepted"
                assert ask(temp, "3", "getState")["state"]["phase"] == "online"
                assert ask(laser, "3", "getState")["state"]["phase"] == "online"
                assert ask(temp, "4", "set", {"parameter": "TCADJTEMP", "value": 27})["type"] == "accepted"
                assert ask(temp, "5", "save", {"parameter": "TCADJTEMP"})["type"] == "accepted"
                assert ask(laser, "4", "refreshWidths")["type"] == "accepted"
                assert ask(laser, "5", "mode", {"internal": False})["type"] == "accepted"
                assert ask(laser, "6", "emit", {"widthIndex": 0, "frequencyKhz": 7, "powerPercent": 10})["type"] == "error"
                command_id = "0000000000000001"
                result = ask(motion, command_id, "gimbalCommand",
                             {"requestId": command_id, "action": "stop", "values": {}})
                assert result["type"] == "gimbalResult" and result["requestId"] == command_id and result["ok"], result
                unrelated.settimeout(.15)
                try:
                    raise AssertionError("gimbal result leaked: " + str(unrelated.recv()))
                except websocket.WebSocketTimeoutException:
                    pass
                assert ask(laser, "disconnect-l", "disconnect")["type"] == "accepted"
                assert ask(temp, "disconnect-t", "disconnect")["type"] == "accepted"
                assert ask(laser, "7", "getState")["state"]["phase"] == "offline"
            with closing(connect(total, "/control")) as root, closing(connect(cdl5, "/control")) as card, \
                 closing(connect(cdl5, "/spectra")) as spectrum:
                root_state = ask(root, "1", "getState")
                assert root_state["type"] == "snapshot"
                assert {task["id"] for task in root_state["tasks"]} == {"fixed", "cycle", "snake"}
                task = ask(root, "2", "getTask", {"id": "cycle"})
                assert task["task"]["ready"] and len(task["devices"]) == 2
                assert ask(card, "1", "getState")["phase"] == "idle"
                assert ask(card, "fixed", "enumerateConnections")["type"] == "error"
                assert ask(card, "disconnect-fixed", "disconnect")["type"] == "accepted"
                assert ask(card, "override-fixed", "connect", {"resource": "/dev/ttyUSB0"})["type"] == "error"
                assert ask(card, "connect-fixed", "connect")["type"] == "accepted"
                assert ask(card, "2", "start")["type"] == "accepted"
                payload = spectrum.recv()
                assert isinstance(payload, bytes)
                print(f"WebSocket binary: {len(payload)} bytes; SHA256 {exact(payload, want)}; no mismatch", flush=True)
                listing = ask(card, "3", "listDirectories")
                assert listing["parent"] is None and listing["directories"][0]["name"] == child.name, listing
                outside = ask(card, "4", "saveDirectory", {"directory": str(storage.parent)})
                assert outside["type"] == "storageError", outside
                selected = ask(card, "5", "saveDirectory", {"directory": str(child)})
                assert selected["type"] == "storageState" and selected["frameBytes"] == 1843200, selected
                assert ask(card, "6", "startSaving")["saving"]
                assert ask(card, "7", "start")["type"] == "accepted"
                for _ in range(40):
                    state = ask(card, "8", "storageStatus")
                    if not state["writing"] and state["saved"] == 1:
                        break
                    time.sleep(0.05)
                else:
                    raise AssertionError(f"recording failed: {state}")
                expect_name = f'{recorded["frameTimeMs"]}_{recorded["sessionId"]}_{recorded["frameSeq"]}_{recorded["accumSec"]}_NA_NA_0.bin'
                output = child / expect_name
                # Current board's originalDoubles = native float32-to-float64 widening,
                # four complete slot-major planes, with no CDSP or V5 headers.
                old_disk = b"".join(struct.pack("<d", f) for (f,) in struct.iter_unpack("<f", want[64:]))
                print(f"Saved original spectrum: {len(old_disk)} bytes; SHA256 {exact(output.read_bytes(), old_disk)}",
                      flush=True)
                assert not list(child.glob("*.part"))
                # Replaying the exact same captured timestamp/sequence must not overwrite it.
                assert ask(card, "9", "start")["type"] == "accepted"
                for _ in range(40):
                    duplicate = ask(card, "10", "storageStatus")
                    if not duplicate["saving"] and duplicate["failure"]:
                        break
                    time.sleep(0.05)
                else:
                    raise AssertionError(f"duplicate did not disarm saving: {duplicate}")
                assert exact(output.read_bytes(), old_disk) == sha256(old_disk).hexdigest()
                assert not list(child.glob("*.part"))
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=5)


if __name__ == "__main__":
    main(*sys.argv[1:])
