#!/usr/bin/env python3
"""Sends pedal commands over the serial console and prints the replies. Standard library only.

    tools/console.py [--port /dev/cu.usbmodemXXXX] [--seconds 4] "pedal status" ["pedal stream on" ...]

Commands go out 1.5 s apart; everything received until --seconds after the last one is printed.
Without --port it uses the only /dev/cu.usbmodem* device.
"""
import argparse
import glob
import os
import re
import select
import sys
import termios
import time

ap = argparse.ArgumentParser()
ap.add_argument("--port")
ap.add_argument("--seconds", type=float, default=3.0)
ap.add_argument("commands", nargs="*")
args = ap.parse_args()

port = args.port
if not port:
    ports = glob.glob("/dev/cu.usbmodem*")
    if len(ports) != 1:
        sys.exit(f"pass --port: found {ports or 'no ports'}")
    port = ports[0]

fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
attrs = termios.tcgetattr(fd)
attrs[0] = attrs[1] = attrs[3] = 0
attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
attrs[4] = attrs[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, attrs)
termios.tcflush(fd, termios.TCIOFLUSH)

commands = list(args.commands)
end = time.time() + 1.0 + 1.5 * len(commands) + args.seconds
next_send = time.time() + 0.5
text = b""
while time.time() < end:
    if commands and time.time() >= next_send:
        for ch in (commands.pop(0) + "\r").encode():
            os.write(fd, bytes([ch]))
            time.sleep(0.003)  # the shell drops characters typed faster
        next_send = time.time() + 1.5
    if select.select([fd], [], [], 0.05)[0]:
        try:
            text += os.read(fd, 4096)
        except BlockingIOError:
            pass
os.close(fd)

out = re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", text.decode(errors="replace")).replace("\r", "")
print("\n".join(l for l in out.split("\n") if l.strip() not in ("uart:~$", "")))
