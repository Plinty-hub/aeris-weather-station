"""Capture each demo weather variant from the real device (development only)."""
from __future__ import annotations

import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from capture_hardware import read_line, wait_for_line  # type: ignore
import serial  # type: ignore


def main() -> None:
    out = ROOT / "artifacts" / "hardware" / "variants"
    out.mkdir(parents=True, exist_ok=True)
    ser = serial.Serial()
    ser.port = "COM3"
    ser.baudrate = 921600
    ser.timeout = 0.1
    ser.dtr = False
    ser.rts = False
    ser.open()
    try:
        ser.rts = True
        time.sleep(0.12)
        ser.rts = False
        time.sleep(0.08)
        ser.reset_input_buffer()
        boot = wait_for_line(ser, b"rendered", 25)
        print(boot.decode("utf-8", "replace").strip().splitlines()[-1])
        time.sleep(0.3)
        for variant in range(12):
            ser.reset_input_buffer()
            ser.write(b"w")
            ser.flush()
            log = wait_for_line(ser, b"[demo] variant=", 9)
            print(log.decode("utf-8", "replace").strip().replace("\r", " | "))
            time.sleep(0.25)
            if variant == 11:
                ser.write(b"u")
                ser.flush()
                u = wait_for_line(ser, b"[demo] metric=", 5)
                print(u.decode("utf-8", "replace").strip())
                time.sleep(0.2)
            ser.write(b"s")
            ser.flush()
            header = wait_for_line(ser, b"[dump] start", 8)
            raw = bytearray()
            while len(raw) < 320 * 240 * 2:
                raw.extend(ser.read(320 * 240 * 2 - len(raw)))
            tail = wait_for_line(ser, b"[dump] end", 5)
            time.sleep(0.2)
            (out / f"variant{variant:02d}.rgb565").write_bytes(raw)
            print(f"  saved variant{variant:02d} ({len(raw)} bytes)")
    finally:
        ser.close()


if __name__ == "__main__":
    main()
