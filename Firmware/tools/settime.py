#!/usr/bin/env python3
"""Set the frog device's RTC to Georgian time over SWD.

    make settime                 (or: python tools/settime.py)

1. Gets the time from NTP (no extra packages needed) and converts it to
   Georgian local time, UTC+4, no daylight saving (CFG_UTC_OFFSET_MIN).
2. Wakes the board with a hardware reset over SWD (skip it with --no-reset
   if the frog is already awake: press BTN1 first). The firmware only reads
   the mailbox while awake, and stays awake about 30 s after a wake.
3. Measures how long one STM32_Programmer_CLI hot-plug run takes, then
   starts the write so it lands on a whole second, and writes a
   SetTimeMailbox (app/settime.h) into the running MCU's RAM: the three
   words with the date, the time and the check first, the magic word last.
4. Reads the magic back: 0 means the firmware took the request and wrote
   it into the RV-3028.

The mailbox address comes from the .map file (symbol g_settime_mailbox,
in .noinit at the start of RAM).
"""
import argparse
import datetime as dt
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import time

MAGIC = 0x54494D45            # "TIME", SETTIME_MAGIC
UTC_OFFSET_MIN = 240          # CFG_UTC_OFFSET_MIN: Georgia, UTC+4
MIN_YEAR, MAX_YEAR = 2026, 2099
NTP_SERVERS = ["pool.ntp.org", "time.google.com", "time.cloudflare.com", "time.windows.com"]
NTP_EPOCH = 2208988800        # 1900-01-01 to 1970-01-01
CLI_DEFAULT = r"C:\Program Files\STMicroelectronics\STM32Cube\STM32CubeProgrammer\bin\STM32_Programmer_CLI.exe"
WRITE_BEFORE_EXIT_S = 0.15    # the memory write happens this long before the CLI exits


# ------------------------------------------------------------------ mailbox
def fnv1a(data: bytes) -> int:
    h = 0x811C9DC5
    for b in data:
        h = ((h ^ b) * 0x01000193) & 0xFFFFFFFF
    return h


def mailbox_words(t: dt.datetime):
    """The four 32-bit words of a SetTimeMailbox for local time t."""
    if not (MIN_YEAR <= t.year <= MAX_YEAR):
        raise ValueError(f"year {t.year} outside {MIN_YEAR}..{MAX_YEAR}: the firmware would reject it")
    fields = struct.pack("<IHBBBBBB", MAGIC, t.year, t.month, t.day, t.hour, t.minute, t.second, 0)
    check = fnv1a(fields)
    raw = fields + struct.pack("<I", check)
    return list(struct.unpack("<4I", raw))


def self_test():
    # Same vector as test/host/test_settime.c (settime_check of 2026-12-24 00:00:05).
    w = mailbox_words(dt.datetime(2026, 12, 24, 0, 0, 5))
    assert w[0] == MAGIC, hex(w[0])
    assert w[3] == 0xA19CE274, hex(w[3])
    assert w[1] == 2026 | (12 << 16) | (24 << 24), hex(w[1])
    assert w[2] == 0 | (0 << 8) | (5 << 16), hex(w[2])
    assert to_georgia(dt.datetime(2026, 12, 23, 20, 0, 0, tzinfo=dt.timezone.utc)) == dt.datetime(2026, 12, 24, 0, 0, 0)
    print("self test ok")


# ------------------------------------------------------------------ time
def ntp_offset(server: str, timeout: float = 2.0) -> float:
    """Seconds to add to time.time() to get NTP time (SNTP, RFC 4330)."""
    pkt = bytearray(48)
    pkt[0] = 0x23                                  # LI 0, version 4, client
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(timeout)
        t1 = time.time()
        tx = t1 + NTP_EPOCH
        pkt[40:48] = struct.pack("!II", int(tx), int((tx % 1) * 2**32))
        s.sendto(pkt, (server, 123))
        data, _ = s.recvfrom(512)
        t4 = time.time()
    if len(data) < 48 or (data[0] & 0x07) != 4 or data[1] == 0:
        raise OSError("bad NTP reply")
    def ts(off):
        sec, frac = struct.unpack("!II", data[off:off + 8])
        return sec - NTP_EPOCH + frac / 2**32
    t2, t3 = ts(32), ts(40)
    return ((t2 - t1) + (t3 - t4)) / 2.0


def get_offset() -> float:
    for server in NTP_SERVERS:
        try:
            offs = sorted(ntp_offset(server) for _ in range(3))
            off = offs[1]
            print(f"NTP {server}: PC clock is off by {off:+.3f} s")
            return off
        except OSError as e:
            print(f"NTP {server}: {e}")
    sys.exit("no NTP server answered (use --no-ntp to trust the PC clock)")


def to_georgia(utc: dt.datetime) -> dt.datetime:
    return (utc + dt.timedelta(minutes=UTC_OFFSET_MIN)).replace(tzinfo=None)


# ------------------------------------------------------------------ SWD
def find_cli(arg):
    for c in [arg, os.environ.get("STM32_PROGRAMMER_CLI"), shutil.which("STM32_Programmer_CLI"), CLI_DEFAULT]:
        if c and os.path.exists(c):
            return c
    sys.exit("STM32_Programmer_CLI not found (pass --cli)")


def map_address(path: str) -> int:
    with open(path, encoding="utf-8", errors="replace") as f:
        m = re.search(r"^\s+0x([0-9a-fA-F]+)\s+g_settime_mailbox\s*$", f.read(), re.M)
    if not m:
        sys.exit(f"g_settime_mailbox not found in {path}: build with `make app` first")
    addr = int(m.group(1), 16)
    if addr % 4:
        sys.exit(f"mailbox address 0x{addr:08X} is not word aligned")
    return addr


def run_cli(cli, *args):
    r = subprocess.run([cli, "-c", "port=SWD", "mode=HOTPLUG", *args], capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def read_word(cli, addr):
    rc, out = run_cli(cli, "-r32", f"0x{addr:08X}", "4")
    m = re.search(rf"0x{addr:08X}\s*:\s*([0-9A-Fa-f]{{8}})", out, re.I)
    if rc != 0 or not m:
        sys.exit("could not read the target over SWD:\n" + out[-800:])
    return int(m.group(1), 16)


# ------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", default=os.path.join(os.path.dirname(__file__), "..", "build", "app", "frog.map"))
    ap.add_argument("--cli", help="path to STM32_Programmer_CLI")
    ap.add_argument("--no-reset", action="store_true", help="the frog is awake already (BTN1 pressed)")
    ap.add_argument("--no-ntp", action="store_true", help="trust the PC clock")
    ap.add_argument("--dry-run", action="store_true", help="show what would be written")
    ap.add_argument("--self-test", action="store_true")
    a = ap.parse_args()

    if a.self_test:
        self_test()
        return
    addr = map_address(a.map)
    print(f"mailbox at 0x{addr:08X} ({a.map})")
    off = 0.0 if a.no_ntp else get_offset()

    def now_utc():
        return dt.datetime.fromtimestamp(time.time() + off, dt.timezone.utc)

    if a.dry_run:
        t = to_georgia(now_utc()).replace(microsecond=0)
        print("Georgia time now:", t, " words:", " ".join(f"0x{w:08X}" for w in mailbox_words(t)))
        return

    cli = find_cli(a.cli)
    if not a.no_reset:
        print("waking the board (hardware reset over SWD)...")
        r = subprocess.run([cli, "-c", "port=SWD", "mode=UR", "-hardRst"], capture_output=True, text=True)
        if r.returncode != 0:
            sys.exit("reset failed:\n" + (r.stdout + r.stderr)[-800:])
        time.sleep(1.5)

    # How long a hot-plug run takes (connect, access, disconnect).
    runs = []
    for _ in range(2):
        t0 = time.time()
        if read_word(cli, addr) == MAGIC:
            print("note: an old request was still pending")
        runs.append(time.time() - t0)
    lat = max(runs)
    print(f"one SWD run takes {lat:.2f} s")

    # Pick the second S the write should land on, start early enough.
    lead = lat - WRITE_BEFORE_EXIT_S
    target = (time.time() + off) + lead + 0.3
    target_s = int(target) + 1                     # a whole second, in NTP time
    start_at = target_s - lead                     # NTP time to start the CLI
    while time.time() + off < start_at - 0.02:
        time.sleep(min(0.05, max(0.0, start_at - (time.time() + off) - 0.02)))
    local = to_georgia(dt.datetime.fromtimestamp(target_s, dt.timezone.utc))
    w = mailbox_words(local)
    t0 = time.time() + off
    rc, out = run_cli(cli, "-w32", f"0x{addr + 4:08X}", f"0x{w[1]:08X}", f"0x{w[2]:08X}", f"0x{w[3]:08X}",
                      "-w32", f"0x{addr:08X}", f"0x{w[0]:08X}")
    t1 = time.time() + off
    if rc != 0:
        sys.exit("write failed:\n" + out[-800:])
    print(f"wrote {local:%Y-%m-%d %H:%M:%S} (Georgia); the write landed between "
          f"{t0 - target_s:+.2f} s and {t1 - target_s:+.2f} s of that second")

    time.sleep(0.5)
    if read_word(cli, addr) == 0:
        print("OK: the frog took the time and set its clock.")
    else:
        run_cli(cli, "-w32", f"0x{addr:08X}", "0x00000000")    # never apply a stale time later
        sys.exit("the firmware did not take the request (asleep?). Press BTN1 and run again.")


if __name__ == "__main__":
    main()
