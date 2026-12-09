#!/usr/bin/env python3
"""Decode Stiebel Eltron DEL panel bus frames from a Saleae Logic 2 raw digital CSV export.

Usage:
    python3 decode.py capture.csv --sda 0 --scl 1 [--changes] [--health]

The CSV is what Logic 2 writes with "Export Raw Data" -> CSV (digital.csv):
    Time [s],Channel 0,Channel 1,...

--changes  only print frames whose ID/value differs from the last seen value for that ID
--health   print bus health: glitches (<5 us pulses) and periods with both lines held low
"""
import argparse
import collections
import csv

# Known IDs, see docs/protocol.md. Confidence: C = confirmed, L = likely, ? = unknown
IDS = {
    0x0000: ("active setpoint", "°C×10", "C"),
    0x0005: ("unknown (43.0)", "°C×10?", "?"),
    0x0006: ("eco on/off", "0 off, 1 on", "C"),
    0x0007: ("eco flow limit", "l/min×10", "C"),
    0x000D: ("inlet temperature", "°C×10", "L"),
    0x000E: ("outlet temperature", "°C×10", "L"),
    0x000F: ("flow", "l/min×10", "L"),
    0x0010: ("heating power", "% of rated", "L"),
    0x0018: ("unknown (43.0)", "°C×10?", "?"),
    0x0014: ("rated power (jumper, boot only)", "kW", "L"),
    0x0019: ("preset 1", "°C×10", "C"),
    0x001A: ("preset 2", "°C×10", "C"),
    0x0021: ("off (dial at minimum)", "0 on, 1 off", "L"),
    0x0022: ("operating state", "1 idle, 2 heating, 4/5 start-up", "L"),
    0x0041: ("board heartbeat value", "", "?"),
    0x0042: ("setpoint command", "0x1400 | °C×10", "C"),
    0x004C: ("max setpoint (jumper)", "°C×10", "C"),
    0x004D: ("min setpoint", "°C×10", "C"),
    0x004F: ("unknown", "", "?"),
    0x0051: ("control value? (eco 3)", "signed", "?"),
    0x0052: ("panel heartbeat value", "", "?"),
    0x039F: ("eco table step 1", "", "L"),
    0x03A0: ("eco table step 2", "", "L"),
    0x03A1: ("eco table step 3", "", "L"),
}

NODES = {0x00: "ALL", 0x20: "BOARD", 0x28: "PANEL"}


def crc8(data, poly=0x49):
    """CRC-8, poly 0x49, init 0x00, no reflection, no final XOR."""
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = ((crc << 1) ^ poly) & 0xFF if crc & 0x80 else (crc << 1) & 0xFF
    return crc


def load(path, sda, scl):
    with open(path, newline="") as f:
        reader = csv.reader(f)
        next(reader)
        return [(float(r[0]), int(r[1 + sda]), int(r[1 + scl])) for r in reader]


def frames(rows):
    """Yield (time, bytes, acks) per START..STOP, sampling SDA on rising SCL."""
    cur = None
    prev = rows[0]
    for t, sda, scl in rows[1:]:
        if sda != prev[1] and scl and prev[2]:
            if not sda:
                cur = (t, [])
            elif cur:
                yield finish(cur)
                cur = None
        elif scl and not prev[2] and cur is not None:
            cur[1].append(sda)
        prev = (t, sda, scl)


def finish(cur):
    t, bits = cur
    data, acks = [], ""
    for i in range(0, len(bits) // 9 * 9, 9):
        data.append(int("".join(map(str, bits[i:i + 8])), 2))
        acks += "A" if bits[i + 8] == 0 else "N"
    return t, data, acks


def describe(data):
    if len(data) < 3:
        return ""
    if crc8(data[1:-1]) != data[-1]:
        return "CRC-BAD"
    sender = NODES.get(data[2], f"0x{data[2]:02X}")
    if len(data) >= 6:
        ident = data[3] << 8 | data[4]
        name, unit, conf = IDS.get(ident, ("?", "", "?"))
        val = ""
        if len(data) == 8:
            v = data[5] << 8 | data[6]
            val = f" = {v}" + (f" ({(v & 0x3FF) / 10:.1f} °C)" if ident == 0x0042 else "")
        return f"{sender:5s} cmd {data[1]:02X} id {ident:04X}{val}  [{name}{', ' + unit if unit else ''}]"
    return f"{sender:5s} cmd {data[1]:02X}"


def health(rows):
    for ch, name in ((1, "SDA"), (2, "SCL")):
        last_t, last_v, n = rows[0][0], rows[0][ch], 0
        per_s = collections.Counter()
        for r in rows[1:]:
            if r[ch] != last_v:
                if r[0] - last_t < 5e-6:
                    n += 1
                    per_s[int(last_t)] += 1
                last_t, last_v = r[0], r[ch]
        print(f"{name}: {n} pulses <5 us" + (f", per second: {dict(sorted(per_s.items()))}" if n else ""))
    start = None
    for t, sda, scl in rows:
        low = not sda and not scl
        if low and start is None:
            start = t
        elif not low and start is not None:
            if t - start > 0.005:
                print(f"both lines low {start:.3f} -> {t:.3f} s ({(t - start) * 1e3:.0f} ms)")
            start = None
    if start is not None:
        print(f"both lines low {start:.3f} s -> end of capture")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("csv")
    ap.add_argument("--sda", type=int, default=0, help="Logic channel of SDA (default 0)")
    ap.add_argument("--scl", type=int, default=1, help="Logic channel of SCL (default 1)")
    ap.add_argument("--changes", action="store_true", help="only print value changes")
    ap.add_argument("--health", action="store_true", help="print bus health summary")
    args = ap.parse_args()

    rows = load(args.csv, args.sda, args.scl)
    if args.health:
        health(rows)
        return
    last = {}
    for t, data, acks in frames(rows):
        if not data:
            continue
        if args.changes and len(data) == 8:
            key = (data[2], data[3], data[4])
            if last.get(key) == data[5:7]:
                continue
            last[key] = data[5:7]
        hexs = " ".join(f"{b:02X}" for b in data)
        print(f"{t:10.4f}  {hexs:26s} {acks:9s} {describe(data)}")


if __name__ == "__main__":
    main()
