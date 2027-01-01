#!/usr/bin/env python3
"""Offers the firmware built on this Mac to the watch, over Wi-Fi, until Ctrl+C.
`tools/dev/fw.sh serve` builds it and runs this.

    python3 tools/update/serve.py firmware/build/solis.bin firmware/update-key.pem

The watch asks the whole network, on UDP port 18230; the reply is signed with the
key, which never leaves this Mac (firmware/main/update.c says more). The firmware
is then downloaded over HTTP. It serves that one file and nothing else.
"""
import re
import socket
import subprocess
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from manifest import describe

ASK_PORT = 18230
QUESTION = re.compile(rb"solis-update\? ([0-9a-f]{32})")


def sign(key: Path, message: bytes) -> str:
    return subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(key)],
                          input=message, stdout=subprocess.PIPE,
                          check=True).stdout.hex()


def reply_to(nonce: bytes, text: str, port: int, key: Path) -> bytes:
    signed = f"{text}port {port}\n".encode()
    signature = sign(key, nonce + b"\n" + signed)
    return signed + f"signature {signature}\n".encode()


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    firmware, key = Path(sys.argv[1]).read_bytes(), Path(sys.argv[2])
    text = describe(firmware)

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            if self.path != "/solis.bin":
                self.send_error(404)
                return
            print(f"{self.client_address[0]} is downloading it", flush=True)
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(len(firmware)))
            self.end_headers()
            try:
                self.wfile.write(firmware)
                print(f"{self.client_address[0]} has it", flush=True)
            except OSError:
                print(f"{self.client_address[0]} stopped", flush=True)

        def log_message(self, *args):
            pass

    server = ThreadingHTTPServer(("", 0), Handler)
    port = server.server_address[1]
    threading.Thread(target=server.serve_forever, daemon=True).start()

    asked = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    asked.bind(("", ASK_PORT))
    print(f"Offering {text.split()[1]} ({len(firmware) / 1048576:.1f} MB) to the "
          "watch.\nOn it: Settings > General > Software Update > Check for "
          "updates. Ctrl+C stops.", flush=True)
    try:
        while True:
            question, sender = asked.recvfrom(256)
            match = QUESTION.fullmatch(question)
            if match:
                print(f"{sender[0]} asked", flush=True)
                asked.sendto(reply_to(match[1], text, port, key), sender)
    except KeyboardInterrupt:
        print()


if __name__ == "__main__":
    main()
