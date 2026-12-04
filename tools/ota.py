#!/usr/bin/env python3
"""Over-the-air firmware update of the Clawd board over Wi-Fi — no BOOT button.

    python tools/ota.py [COM10] [firmware.bin]

Asks the board for its address and clawd.local key over USB ("#net", the board
does not reboot), uploads the image to /update and waits for the new boot.
Default image: firmware/.pio/build/cyd/firmware.bin. Uses pyserial.
"""
import os
import sys
import time
import urllib.request
import uuid

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM10"
here = os.path.dirname(os.path.abspath(__file__))
image = sys.argv[2] if len(sys.argv) > 2 else os.path.join(here, "..", "firmware", ".pio", "build", "cyd", "firmware.bin")

s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 0.2
s.dtr = s.rts = False
s.open()
time.sleep(0.3)
s.reset_input_buffer()
ip = key = None
for _ in range(3):
    s.write(b"\n#net\n")
    end, buf = time.time() + 4, b""
    while time.time() < end and ip is None:
        buf += s.read(4096)
        for line in buf.decode("utf-8", "replace").splitlines():
            if line.startswith("# net "):
                parts = line.split()
                if len(parts) >= 4:
                    ip, key = parts[2], parts[3]
    if ip:
        break
if not ip:
    # older firmware: its self-test (tools/device-test.py) reports "# st net <ip> <key>"
    print("no answer to #net — asking via #selftest (screens will switch for ~1 min)")
    s.write(b"\n#selftest\n")
    end, buf = time.time() + 90, b""
    while time.time() < end and ip is None:
        buf += s.read(4096)
        for line in buf.decode("utf-8", "replace").splitlines():
            if line.startswith("# st net "):
                parts = line.split()
                if len(parts) >= 5:
                    ip, key = parts[3], parts[4]
    if ip:  # let the self-test finish before the upload
        end = time.time() + 90
        while time.time() < end and b"# st done" not in buf:
            buf += s.read(4096)
if not ip:
    sys.exit("the board did not answer #net (old firmware? flash once over USB with BOOT)")
if ip == "-":
    sys.exit("the board is not on Wi-Fi")

data = open(image, "rb").read()
boundary = uuid.uuid4().hex
body = (f"--{boundary}\r\nContent-Disposition: form-data; name=\"firmware\"; filename=\"firmware.bin\"\r\n"
        f"Content-Type: application/octet-stream\r\n\r\n").encode() + data + f"\r\n--{boundary}--\r\n".encode()
req = urllib.request.Request(f"http://{ip}/update", data=body, method="POST")
req.add_header("Content-Type", f"multipart/form-data; boundary={boundary}")
req.add_header("X-Clawd-Key", key)
print(f"uploading {len(data)} B to http://{ip}/update …")
t = time.time()
for attempt in range(3):  # Wi-Fi uploads occasionally drop (seen: reset connection, HTTP 500)
    try:
        with urllib.request.urlopen(req, timeout=180) as r:
            print(f"{r.status} {r.read()[:60]!r} in {time.time() - t:.0f} s")
        break
    except Exception as e:  # noqa: BLE001
        print(f"attempt {attempt + 1} failed: {e}")
        time.sleep(3)
else:
    log = s.read(65536).decode("utf-8", "replace")
    print("\n".join(l for l in log.splitlines() if "[E]" in l or "pdate" in l or l.startswith("#"))[-1500:])
    sys.exit(1)

# the board reboots ~1 s after answering; wait for the new boot banner
end, buf = time.time() + 40, b""
while time.time() < end:
    buf += s.read(4096)
    if b"# boot: first frame" in buf:
        print("rebooted into the new firmware")
        break
else:
    print("no boot banner within 40 s — check the board")
s.close()
