#!/usr/bin/env python3
"""Boots the NETTEST floppy (nettest.c) with an NE2000 on the slirp backend
and serves the connections it makes on port 8099 of this PC.

Usage: run_nettest.py <image_loader or dosbox-x-aar> <floppy.img> <seconds> [--image <image>]

Prints the program's lines and checks: the answers of the name server, the sum
of 4 MB fetched, the bytes of 1 MB sent and 60 short connections.
"""
import os
import random
import re
import shutil
import signal
import socketserver
import subprocess
import sys
import tempfile
import threading

DATA = random.Random(1).randbytes(4 << 20)
EXPECT_UP = bytes((k * 7 + (k >> 8)) & 255 for k in range(65536))
up_ok = []


class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        c = self.request.recv(1)
        if c == b"G":
            self.request.sendall(DATA)
        elif c == b"E":
            self.request.sendall(b"e")
        elif c == b"P":
            got = bytearray(b"P")
            while part := self.request.recv(65536):
                got += part
            block = b"P" + EXPECT_UP[1:]
            up_ok.append(bytes(got) == block * 16)
            self.request.sendall(len(got).to_bytes(4, "little"))


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def main():
    exe, floppy, seconds = sys.argv[1], os.path.abspath(sys.argv[2]), int(sys.argv[3])
    image = os.path.abspath(sys.argv[sys.argv.index("--image") + 1]) if "--image" in sys.argv else None
    server = Server(("127.0.0.1", 8099), Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    with tempfile.TemporaryDirectory() as tmp:
        shutil.copy(floppy, os.path.join(tmp, "floppy.img"))
        runner = [*(["--root", tmp] if image else []), "--", *([image] if image else [])]
        cmd = [*os.environ.get("AAR_TEST_WRAPPER", "").split(), exe, "--headless", "--no-gl", "--net", *runner,
               "-defaultconf", "-nopromptfolder", "-aarstats", "-set", "dosbox memsize=32", "-set", "cpu cycles=max 110%",
               "-set", "cpu cputype=pentium_mmx", "-set", "cpu core=dynamic",
               "-set", "cpu use dynamic core with paging on=true", "-set", "sdl showmenu=false",
               "-set", "dos floppy drive data rate limit=0", "-set", "fdc, primary instant mode=true",
               "-set", "ne2000 ne2000=true", "-set", "ne2000 nicirq=10", "-set", "ne2000 backend=slirp",
               "-set", "serial serial1=file file:serial.txt",
               "-c", "imgmount a floppy.img -t floppy", "-c", "boot a:"]
        with open(os.path.join(tmp, "out.txt"), "wb") as out:
            proc = subprocess.Popen(cmd, stdout=out, stderr=subprocess.STDOUT, cwd=tmp)
            try:
                proc.wait(timeout=seconds)
            except subprocess.TimeoutExpired:
                proc.send_signal(signal.SIGTERM)
                try:
                    proc.wait(timeout=20)
                except subprocess.TimeoutExpired:
                    proc.kill()
        log = open(os.path.join(tmp, "out.txt"), errors="replace").read()
        path = os.path.join(tmp, "serial.txt")
        text = open(path, "rb").read().decode("ascii", "replace").replace("\r", "") if os.path.exists(path) else ""
    keep = os.environ.get("NETTEST_KEEP")
    if keep:
        open(keep, "w").write(text + "\n=====\n" + log)
    print("\n".join(l for l in log.split("\n") if re.search("SLIRP|slirp|NE2000|aarpc", l)))
    start = text.find("NET start")
    part = text[start:] if start >= 0 else ""
    print(part or text[-1500:])
    total = 0
    for b in DATA:
        total = (total * 31 + b) & 0xFFFFFFFF
    checks = {
        "name server": re.search(r"name length .*\n  flags 00008180\n  answers 00000001\n  address 7F000001", part),
        "type 28 is empty": re.search(r"type 28 length .*\n  flags 00008180\n  answers 00000000", part),
        "missing name": re.search(r"no name length .*\n  flags 0000818[23]\n", part),
        "4 MB fetched": f"got bytes {len(DATA):08X}" in part and f"got sum {total:08X}" in part,
        "1 MB sent": up_ok == [True] and "server got 00100000" in part,
        "60 connections": "short connections 0000003C" in part,
        "end": "NET end" in part,
    }
    for name, ok in checks.items():
        print("ok  " if ok else "FAIL", name)
    return 0 if all(checks.values()) else 1


if __name__ == "__main__":
    sys.exit(main())
