#!/usr/bin/env python3
"""Firmware statistics, as in docs/firmware-stats.md. Standard library only.

    tools/stats.py size                  memory use of build/, by part
    tools/stats.py load [--seconds 20]   processor load and stack use, from a pedal that runs the measuring
                                         firmware: the normal build plus -DEXTRA_CONF_FILE=<repo>/tools/stats.conf
"""
import argparse
import collections
import glob
import os
import re
import select
import sys
import termios
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RAM = 0x20000000

# Library name patterns, first match wins.
PARTS = [
    ("Pedal", r"libapp\.a"),
    ("Bluetooth radio (Nordic SoftDevice Controller, MPSL)", r"softdevice|mpsl|nrf__subsys__bluetooth__controller"),
    ("Bluetooth host", r"bluetooth|net_buf"),
    ("Encryption", r"cracen|psa|crypto|mbedtls|security"),
    ("Console, logging and settings", r"libzephyr\.a|shell|settings|zms|logging|fs"),
    ("Kernel and processor support", r"kernel|arch|isr_tables|soc|cmse|offsets"),
    ("C library", r"libc|picolibc|libgcc|libm\.a|c_lib"),
    ("Drivers", r"drivers|nrfx|hal"),
]


def size(build):
    text = open(os.path.join(build, "zephyr/zephyr.map")).read()
    text = text[text.index("Linker script and memory map"):]
    text = re.sub(r"^( \S+)\n\s+", r"\1 ", text, flags=re.M)
    flash, ram = collections.Counter(), collections.Counter()
    pieces = []
    for section, addr, n, file in re.findall(r"^ (\S+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S.*)$", text, re.M):
        if int(n, 16) and re.search(r"\.(a\(|obj$|o$)", file) and not re.match(r"\.(debug|comment|ARM\.attr)", section):
            pieces.append((int(addr, 16), int(n, 16), section, file))
    pieces.sort(key=lambda p: p[0])
    end = 0
    for i, (addr, n, section, file) in enumerate(pieces):
        # Identical texts are stored once but listed with every file, so a piece ends where the next begins.
        following = next((p[0] for p in pieces[i + 1:i + 50] if p[0] > addr), addr + n)
        n = min(n, following - addr) if addr >= end else 0
        end = max(end, addr + n)
        part = next((name for name, pattern in PARTS if re.search(pattern, file)), "Other")
        if addr >= RAM:
            ram[part] += n
            if re.match(r"\.?(data|ramfunc)|_static|\._", section):
                flash[part] += n  # starting values are copied from flash
        else:
            flash[part] += n
    print(f"{'':56}{'flash':>9}{'RAM':>9}")
    for part in sorted(flash | ram, key=lambda p: -flash[p]):
        print(f"{part:56}{flash[part]:9,}{ram[part]:9,}")
    print(f"{'Sum (without alignment gaps)':56}{sum(flash.values()):9,}{sum(ram.values()):9,}")


class Console:
    def __init__(self):
        ports = glob.glob("/dev/cu.usbmodem*")
        if len(ports) != 1:
            sys.exit(f"expected one pedal, found {ports or 'none'}")
        self.fd = os.open(ports[0], os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
        attrs = termios.tcgetattr(self.fd)
        attrs[0] = attrs[1] = attrs[3] = 0
        attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
        attrs[4] = attrs[5] = termios.B115200
        termios.tcsetattr(self.fd, termios.TCSANOW, attrs)

    def run(self, command, seconds):
        termios.tcflush(self.fd, termios.TCIFLUSH)
        for c in f"{command}\r".encode():  # slowly: the console is polled
            os.write(self.fd, bytes([c]))
            time.sleep(0.005)
        out, end = b"", time.time() + seconds
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                out += os.read(self.fd, 4096)
        return re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", out.decode(errors="replace")).replace("\r", "")


def threads(console):
    """{name: (run time in us, stack size, stack used)} and when it was read, by the pedal's clock in ms."""
    out = console.run("kernel uptime", 0.3)
    uptime = int(re.search(r"Uptime: (\d+)", out).group(1))
    out = console.run("kernel thread list", 2.0)
    found = {}
    for block in re.split(r"\n(?=[ *]?0x[0-9a-f]{8} )", out):
        name = re.match(r"[ *]?0x[0-9a-f]{8} (.*)", block.strip("\n"))
        cycles = re.search(r"Total execution cycles: (\d+)", block)
        stack = re.search(r"stack size (\d+), unused \d+, usage (\d+)", block)
        if name and stack:
            if not cycles:
                sys.exit("this firmware doesn't measure run times: build it with tools/stats.conf")
            found[name.group(1).strip()] = (int(cycles.group(1)), int(stack.group(1)), int(stack.group(2)))
    return uptime, found


def load(seconds):
    console = Console()
    t0, before = threads(console)
    time.sleep(seconds)
    t1, after = threads(console)
    span = (t1 - t0) * 1000
    if not after or before.keys() != after.keys():
        sys.exit(f"couldn't read the threads twice: {sorted(before)} {sorted(after)}")
    rows, busy = [], 0.0
    for name, (cycles, stack, used) in after.items():
        share = 100 * ((cycles - before[name][0]) & 0xffffffff) / span
        rows.append((share, name, used, stack))
        if name.startswith("idle"):
            idle = share
        else:
            busy += share
    print(f"over {span / 1e6:.1f} s: idle {idle:.1f}%, threads {busy:.1f}%, interrupts and the rest {100 - idle - busy:.1f}%")
    print(f"{'thread':24}{'load':>8}{'stack used':>14}")
    for share, name, used, stack in sorted(rows, reverse=True):
        print(f"{name:24}{share:7.2f}%{used:7} of {stack:<5} {100 * used // stack}%")


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = ap.add_subparsers(dest="what", required=True)
p = sub.add_parser("size")
p.add_argument("--build", default=os.path.join(ROOT, "build"))
p = sub.add_parser("load")
p.add_argument("--seconds", type=float, default=20)
args = ap.parse_args()
size(args.build) if args.what == "size" else load(args.seconds)
