#!/usr/bin/env python3
"""Self-test of the real Clawd board over USB + its web API.

    python tools/device-test.py [COM10]

Sends "#selftest" on the USB serial (the board does not reboot), prints the
board's own checks (screens, memory, frame time, storage, Wi-Fi, time, data,
LED), then tests clawd.local's HTTP API with the key the board reports.
Uses pyserial (PlatformIO's Python has it). Exit code = number of failures.
"""
import gzip
import json
import re
import sys
import time
import urllib.error
import urllib.request

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM10"
fails = 0


def report(ok, what):
    global fails
    print(("ok:   " if ok else "FAIL: ") + what)
    if not ok:
        fails += 1


s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 0.2
s.dtr = s.rts = False  # opening must not reset the board
s.open()
time.sleep(0.3)
s.reset_input_buffer()
s.write(b"\n#selftest\n")

print(f"== self-test on the board ({port})")
buf, net, done, started = b"", None, False, False
deadline = time.time() + 120
while time.time() < deadline and not done:
    buf += s.read(4096)
    while b"\n" in buf:
        raw, buf = buf.split(b"\n", 1)
        line = raw.decode("utf-8", "replace").rstrip("\r")
        if re.search(r"Guru Meditation|Backtrace:|abort\(\)|assert failed|rst:0x", line):
            report(False, "crash/reboot: " + line)
            done = True
        m = re.match(r"# st (ok|FAIL|info) (.*)", line)
        if m:
            started = True
            kind, rest = m.groups()
            if kind == "FAIL":
                fails += 1
            print({"ok": "ok:   ", "FAIL": "FAIL: ", "info": "info: "}[kind] + rest)
        elif line.startswith("# st start"):
            started = True
        elif line.startswith("# st net "):
            parts = line.split()
            net = (parts[3], parts[4]) if len(parts) >= 5 else None
        elif line.startswith("# st done"):
            done = True
        elif "[E][" in line and started:
            print("log:  " + line)
s.close()
if not started:
    report(False, "the board did not answer #selftest (old firmware? wrong port?)")
elif not done:
    report(False, "self-test did not finish in 120 s")

if net and net[0] and net[0] != "0.0.0.0":
    ip, key = net
    base = f"http://{ip}"
    print(f"== web API ({base})")

    def get(path, key_hdr=True, timeout=10):
        req = urllib.request.Request(base + path)
        if key_hdr:
            req.add_header("X-Clawd-Key", key)
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                data = r.read()
                if r.headers.get("Content-Encoding") == "gzip":
                    data = gzip.decompress(data)
                return r.status, data
        except urllib.error.HTTPError as e:
            return e.code, e.read()
        except Exception as e:  # noqa: BLE001
            return 0, str(e).encode()

    t = time.time()
    code, body = get("/", key_hdr=False)
    report(code == 200 and b"clawd" in body.lower(), f"page / -> {code}, {len(body)} B, {int((time.time()-t)*1000)} ms")
    code, _ = get("/api/state", key_hdr=False)
    report(code == 401, f"/api/state without the key -> {code} (expected 401)")
    code, body = get("/api/state")
    try:
        st = json.loads(body)
        report(code == 200 and all(k in st for k in ("pet", "settings", "sys")),
               f"/api/state -> {code}, {len(body)} B, keys: {', '.join(list(st)[:12])}")
        sysd = st.get("sys", {})
        print(f"info: sys heap {sysd.get('heap')} min {sysd.get('min_heap')}")
    except Exception as e:  # noqa: BLE001
        report(False, f"/api/state is not JSON ({code}): {e}")
    nets, seen = None, []
    for _ in range(20):
        code, body = get("/api/wifi/scan")
        seen.append(f"{code} {body[:60]!r}")
        try:
            v = json.loads(body)
        except Exception:  # noqa: BLE001
            v = None
        if isinstance(v, list):
            nets = v
            break
        time.sleep(1)
    report(nets is not None and len(nets) > 0, f"wifi scan -> {len(nets) if nets else 0} networks")
    if not nets:
        print("info: scan answers: " + " | ".join(seen[:6]))
    code, _ = get("/nope")
    print(f"info: unknown path -> {code}")
elif started:
    print("info: no Wi-Fi — web API skipped")

print(f"== {'all checks passed' if fails == 0 else f'{fails} failure(s)'}")
sys.exit(fails)
