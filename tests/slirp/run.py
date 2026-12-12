#!/usr/bin/env python3
"""Test SLIRP networking with an Atari program using the NatFeat Ethernet driver.
SPDX-License-Identifier: GPL-2.0-or-later

The program (guest.hex, built from guest.c and entry.S) is started by EmuTOS
as the bootstrap program. Over SLIRP it gets an address by DHCP, resolves
example.com through SLIRP's DNS proxy, echoes UDP and fetches HTTP from two
servers this script runs on 127.0.0.1 (which the guest reaches through the
SLIRP router address), restarts the receiver three times, and finally shuts
the emulator down while the receiver is active. This runs twice: on the
default 10.0.2.0/24 network and on 10.42.0.0/24.
"""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import threading

HERE = Path(__file__).resolve().parent
REQUIRED = ("PASS DHCP", "PASS DNS", "PASS ARP UDP TCP HTTP restart", "PASS shutdown with active receiver")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--emulator", type=Path, required=True, help="aranym binary built with SLIRP")
    parser.add_argument("--firmware", type=Path, required=True, help="EmuTOS image (emutos-aranym.img)")
    parser.add_argument("--output", type=Path, required=True, help="directory for the emulator logs")
    args = parser.parse_args()
    emulator = args.emulator.resolve(strict=True)
    firmware = args.firmware.resolve(strict=True)
    args.output.mkdir(parents=True, exist_ok=True)
    requests, datagrams = [], []
    stop = threading.Event()

    class HTTP(BaseHTTPRequestHandler):
        def do_GET(self):
            match = re.fullmatch(r"/aranym-slirp/([0-2])", self.path)
            if not match:
                self.send_error(400)
                return
            requests.append(self.path)
            body = ("ARANYM SLIRP HTTP PASS " + match[1]).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    http = ThreadingHTTPServer(("127.0.0.1", 0), HTTP)
    udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp.bind(("127.0.0.1", 0))
    udp.settimeout(0.2)

    def echo():
        while not stop.is_set():
            try:
                body, peer = udp.recvfrom(4096)
            except socket.timeout:
                continue
            datagrams.append(body.decode("ascii", errors="replace"))
            udp.sendto(body, peer)

    threads = [threading.Thread(target=http.serve_forever, daemon=True), threading.Thread(target=echo, daemon=True)]
    for thread in threads:
        thread.start()
    try:
        # tell a host without DNS apart from a SLIRP DNS failure
        socket.getaddrinfo("example.com", 80, socket.AF_INET)
        template = bytes.fromhex((HERE / "guest.hex").read_text())
        for label, router, guest in (("default", "10.0.2.2", "10.0.2.15"), ("custom", "10.42.0.2", "10.42.0.15")):
            with tempfile.TemporaryDirectory(prefix="aranym-slirp-") as directory:
                root = Path(directory)
                # the program has placeholders for the two server ports
                code = template
                for marker, port in ((0xa55a1234, http.server_port), (0xa55a5678, udp.getsockname()[1])):
                    before = marker.to_bytes(4, "big")
                    if code.count(before) != 1:
                        raise RuntimeError("port placeholder missing in guest.hex")
                    code = code.replace(before, port.to_bytes(4, "big"))
                program = root / "NETTEST.PRG"
                program.write_bytes(code)
                config = root / "config"
                config.write_text(
                    f"[GLOBAL]\nFastRAM = 8\nEmuTOS = {firmware}\nBootstrap = {program}\nTOS =\nFloppy =\n"
                    f"[ETH0]\nType = slirp\nTunnel =\nHostIP = {router}\nAtariIP = {guest}\n"
                    "Netmask = 255.255.255.0\nMAC = 52:54:00:12:34:56\n")
                environment = {key: value for key, value in os.environ.items() if not key.startswith("SDL_")}
                environment.update(HOME=str(root), SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
                log = args.output / ("slirp-" + label + ".txt")
                first_request, first_datagram = len(requests), len(datagrams)
                failure = None
                with log.open("w") as stream:
                    process = subprocess.Popen([str(emulator), "-c", str(config)], cwd=root, env=environment,
                                               stdout=stream, stderr=subprocess.STDOUT)
                    try:
                        status = process.wait(timeout=60)
                        if status != 0:
                            failure = "emulator exit status %d" % status
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()
                        failure = "timeout"
                text = log.read_text(errors="replace")
                missing = [marker for marker in REQUIRED if "SLIRP_GUEST " + marker not in text]
                missing += ["HTTP request %d" % i for i in range(3) if "/aranym-slirp/%d" % i not in requests[first_request:]]
                missing += ["UDP datagram %d" % i for i in range(3) if "ARANYM SLIRP UDP %d" % i not in datagrams[first_datagram:]]
                if "SLIRP_GUEST FAIL" in text:
                    missing.append("no guest failure")
                if failure or missing:
                    print(text[-10000:])
                    raise SystemExit("FAIL (%s network): %s" % (label, failure or "missing " + ", ".join(missing)))
                print("PASS (%s network %s/24)" % (label, router))
        print("PASS: DHCP, DNS, UDP, TCP/HTTP, receiver restart and shutdown on both networks")
    finally:
        stop.set()
        http.shutdown()
        http.server_close()
        udp.close()


if __name__ == "__main__":
    main()
