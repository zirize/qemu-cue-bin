#!/usr/bin/env python3
"""Write a small mixed-mode test disc: tests/out/testdisc.cue + testdisc.bin.

Track 1 is MODE1/2352 data (a tiny ISO9660 image, each 2048-byte sector wrapped in a
raw 2352-byte frame), track 2 is 20 seconds of AUDIO (a 440 Hz / 660 Hz stereo tone).
One .bin file and no PREGAP, so run-linux-test.sh can compare the guest's DAE read
byte for byte against the host file.

Needs xorriso, genisoimage or mkisofs to build the ISO9660 part.
"""
import math
import os
import shutil
import struct
import subprocess
import sys
import tempfile

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
AUDIO_SECONDS = 20
RATE = 44100


def bcd(n):
    return ((n // 10) << 4) | (n % 10)


def make_iso(path):
    with tempfile.TemporaryDirectory() as src:
        with open(os.path.join(src, "README.TXT"), "w") as f:
            f.write("qemu-cue-bin test disc\n")
        if shutil.which("xorriso"):
            cmd = ["xorriso", "-as", "mkisofs"]
        elif shutil.which("genisoimage"):
            cmd = ["genisoimage"]
        elif shutil.which("mkisofs"):
            cmd = ["mkisofs"]
        else:
            sys.exit("need xorriso, genisoimage or mkisofs")
        subprocess.run(cmd + ["-quiet", "-V", "CUEBIN_TEST", "-o", path, src], check=True)


def raw_mode1(data):
    """Wrap 2048-byte user-data sectors in 2352-byte MODE1 frames (EDC/ECC left zero)."""
    out = bytearray()
    sync = b"\x00" + b"\xff" * 10 + b"\x00"
    for i in range(len(data) // 2048):
        lba = i + 150
        m, s, f = lba // 4500, (lba // 75) % 60, lba % 75
        out += sync + bytes([bcd(m), bcd(s), bcd(f), 1])
        out += data[i * 2048:(i + 1) * 2048]
        out += b"\x00" * 288
    return bytes(out)


def tone():
    n = RATE * AUDIO_SECONDS
    buf = bytearray()
    for i in range(n):
        left = int(12000 * math.sin(2 * math.pi * 440 * i / RATE))
        right = int(12000 * math.sin(2 * math.pi * 660 * i / RATE))
        buf += struct.pack("<hh", left, right)
    pad = (-len(buf)) % 2352
    return bytes(buf) + b"\x00" * pad


def main():
    os.makedirs(OUT, exist_ok=True)
    with tempfile.TemporaryDirectory() as t:
        iso = os.path.join(t, "data.iso")
        make_iso(iso)
        data = open(iso, "rb").read()
    data += b"\x00" * ((-len(data)) % 2048)
    track1 = raw_mode1(data)
    track2 = tone()
    frames1 = len(track1) // 2352
    with open(os.path.join(OUT, "testdisc.bin"), "wb") as f:
        f.write(track1)
        f.write(track2)
    m, s, fr = frames1 // 4500, (frames1 // 75) % 60, frames1 % 75
    with open(os.path.join(OUT, "testdisc.cue"), "w") as f:
        f.write('FILE "testdisc.bin" BINARY\n'
                "  TRACK 01 MODE1/2352\n"
                "    INDEX 01 00:00:00\n"
                "  TRACK 02 AUDIO\n"
                f"    INDEX 01 {m:02d}:{s:02d}:{fr:02d}\n")
    print(f"wrote {OUT}/testdisc.cue (data {frames1} frames, audio {len(track2) // 2352} frames)")


if __name__ == "__main__":
    main()
