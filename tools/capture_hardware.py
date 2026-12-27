"""Capture the REAL ESP32 framebuffer for each AERIS screen over USB serial.

Requires the optional verification build (AERIS_DEMO_BUILD=1), which adds
115200->921600 baud debug commands: 1..5 select a page, 's' streams 320x240
RGB565 pixels read back from the ILI9341 GRAM with tft.readRect().
"""
from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "_vendor"))
import serial  # type: ignore  # local vendored pyserial


def read_line(ser: serial.Serial, timeout: float = 20.0) -> bytes:
    """Read exactly through a newline, leaving any following binary untouched."""
    data = bytearray()
    end = time.time() + timeout
    while not data.endswith(b"\n") and time.time() < end:
        b = ser.read(1)
        if b:
            data.extend(b)
    if not data.endswith(b"\n"):
        raise TimeoutError(f"timed out waiting for a line; tail={bytes(data[-200:])!r}")
    return bytes(data)


def wait_for_line(ser: serial.Serial, marker: bytes, timeout: float = 20.0) -> bytes:
    data = bytearray()
    end = time.time() + timeout
    while marker not in data and time.time() < end:
        data.extend(read_line(ser, max(0.2, end - time.time())))
    if marker not in data:
        raise TimeoutError(f"timed out waiting for {marker!r}; tail={bytes(data[-200:])!r}")
    return bytes(data)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", default="COM3")
    ap.add_argument("--out", default=str(ROOT / "artifacts" / "hardware"))
    ap.add_argument("--pages", default="0,1,2,3,4")
    args = ap.parse_args()
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    log = bytearray()
    ser = serial.Serial()
    ser.port = args.port
    ser.baudrate = 921600
    ser.timeout = 0.1
    ser.write_timeout = 2
    ser.dtr = False
    ser.rts = False
    ser.open()
    try:
        # Pulse EN through the CH340 RTS line so capture starts at a clean boot.
        ser.rts = True
        time.sleep(0.12)
        ser.rts = False
        time.sleep(0.08)
        ser.reset_input_buffer()
        boot = wait_for_line(ser, b"rendered", 25)
        log.extend(boot)
        print(boot.decode("utf-8", "replace")[-1200:])
        time.sleep(0.4)
        for page in [int(x) for x in args.pages.split(",")]:
            ser.reset_input_buffer()
            ser.write(bytes([ord("1") + page]))
            ser.flush()
            reply = wait_for_line(ser, b"rendered", 8)
            log.extend(reply)
            print(reply.decode("utf-8", "replace").strip())
            time.sleep(0.15)
            ser.write(b"s")
            ser.flush()
            header = wait_for_line(ser, b"[dump] start", 8)
            log.extend(header)
            print(header.decode("utf-8", "replace").strip())
            raw = bytearray()
            while len(raw) < 320 * 240 * 2:
                raw.extend(ser.read(320 * 240 * 2 - len(raw)))
            trailer = wait_for_line(ser, b"[dump] end", 5)
            time.sleep(0.25)
            # Drain any final newline.
            ser.read(16)
            log.extend(raw)
            log.extend(trailer)
            (out / f"page{page}.rgb565").write_bytes(raw)
            print(f"  saved page{page}.rgb565 ({len(raw)} bytes)")
        (out / "serial.log").write_bytes(log)
    finally:
        ser.close()


if __name__ == "__main__":
    main()
