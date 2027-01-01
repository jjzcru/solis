#!/usr/bin/env python3
"""Writes the text that describes a firmware: solis-update.txt, read by the watch
(ui/include/solis_update_info.h).

    python3 tools/update/manifest.py firmware/build/solis.bin [--version 1.2.0] [--notes "What's new"]

Without --version, it's the one inside the firmware, as git describes it.
"""
import argparse
import hashlib
import struct
from pathlib import Path

# Where ESP-IDF puts esp_app_desc_t: after the image's header (24 bytes) and its
# first segment's (8).
APP_DESC = 32
APP_DESC_MAGIC = 0xABCD5432


def describe(firmware: bytes, version: str = "", notes: str = "") -> str:
    if len(firmware) < APP_DESC + 256 or firmware[0] != 0xE9 or \
            struct.unpack_from("<I", firmware, APP_DESC)[0] != APP_DESC_MAGIC:
        raise SystemExit("That isn't an ESP32 firmware file.")
    project = firmware[APP_DESC + 48:APP_DESC + 80].split(b"\0")[0].decode()
    if project != "solis":
        raise SystemExit(f'That firmware is "{project}", not solis.')
    built = firmware[APP_DESC + 16:APP_DESC + 48].split(b"\0")[0].decode()
    elf = firmware[APP_DESC + 144:APP_DESC + 176].hex()
    # One line, and only characters the watch's font has.
    notes = " ".join(notes.encode("ascii", "ignore").decode().split())
    if len(notes) > 200:
        notes = notes[:197] + "..."
    lines = [
        f"version {version or built}",
        f"build {elf[:16]}",
        f"size {len(firmware)}",
        f"sha256 {hashlib.sha256(firmware).hexdigest()}",
    ]
    if notes:
        lines.append(f"notes {notes}")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("firmware", type=Path)
    parser.add_argument("--version", default="")
    parser.add_argument("--notes", default="")
    args = parser.parse_args()
    print(describe(args.firmware.read_bytes(), args.version, args.notes), end="")
