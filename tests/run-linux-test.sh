#!/bin/bash
# Boot a tiny Linux guest against a .cue image and check DAE + analog playback.
#
#   QEMU=/path/to/qemu-system-i386 ./run-linux-test.sh [image.cue] [machine] [tag]
#
# image.cue defaults to the synthetic disc from make-test-disc.py; machine is
# pc (IDE) or q35 (AHCI). The analog path is captured with the wav audiodev and
# checked for real samples; the DAE read is compared with the host .bin file.
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
OUT="$DIR/out"
QEMU="${QEMU:-qemu-system-i386}"
KERNEL="$DIR/guest/vmlinuz-lts"
INITRD="$OUT/initramfs.cpio.gz"
CUE="${1:-$OUT/testdisc.cue}"
MACHINE="${2:-pc}"
TAG="${3:-${MACHINE}}"
ACCEL="${ACCEL:-kvm}"

[ -f "$KERNEL" ] || { echo "missing $KERNEL: run ./fetch-deps.sh first"; exit 1; }
[ -f "$INITRD" ] || bash "$DIR/build-initramfs.sh"
if [ ! -f "$CUE" ] && [ "$CUE" = "$OUT/testdisc.cue" ]; then
    python3 "$DIR/make-test-disc.py"
fi

mkdir -p "$OUT"
WAV="$OUT/analog-${TAG}.wav"
LOG="$OUT/test-${TAG}.log"
rm -f "$WAV" "$LOG"

echo ">>> Testing machine=$MACHINE cue=$(basename "$CUE")"
timeout 60 "$QEMU" \
    -M "$MACHINE" -accel "$ACCEL" \
    -m 512 \
    -display none -vga none -net none \
    -serial "file:$LOG" \
    -monitor none \
    -kernel "$KERNEL" \
    -initrd "$INITRD" \
    -append "console=ttyS0,115200 quiet panic=1" \
    -audiodev "wav,id=wav0,path=$WAV" \
    -cdrom "$CUE" \
    -no-reboot
cat "$LOG"

python3 - "$WAV" "$LOG" "$CUE" <<'PY'
import sys, os, struct, re

wav_path, log_path, cue_path = sys.argv[1:4]
log = open(log_path, errors="replace").read()

if "SUMMARY: fails=0" not in log or "CDDA PROBE EXIT=0" not in log:
    print("ERROR: guest probe reported failures")
    sys.exit(1)

# Analog path: the wav audiodev must hold real 44.1 kHz 16-bit stereo samples
if not os.path.exists(wav_path):
    print(f"ERROR: WAV file {wav_path} not created")
    sys.exit(1)
raw_wav = open(wav_path, "rb").read()
if len(raw_wav) < 44 or raw_wav[:4] != b"RIFF" or raw_wav[8:12] != b"WAVE":
    print(f"ERROR: invalid WAV header ({len(raw_wav)} bytes)")
    sys.exit(1)
nch = struct.unpack_from("<H", raw_wav, 22)[0]
rate = struct.unpack_from("<I", raw_wav, 24)[0]
bits = struct.unpack_from("<H", raw_wav, 34)[0]
pcm = raw_wav[44:]
nframes = len(pcm) // (nch * (bits // 8))
samples = struct.unpack(f"<{len(pcm)//2}h", pcm[:(len(pcm)//2)*2])
nonzero = sum(1 for s in samples if s != 0)
peak = max((abs(s) for s in samples), default=0)
print(f"WAV CHECK: {nch}ch {bits}bit {rate}Hz frames={nframes} ({nframes/rate:.2f}s) nonzero={nonzero} peak={peak}")
if rate != 44100 or nch != 2 or bits != 16 or nframes < 44100 // 2 or nonzero < 1000 or peak < 100:
    print("ERROR: WAV capture is silent, wrong format, or too short")
    sys.exit(1)

# DAE path: compare the guest's FNV-1a of the frames it read with the host .bin
# (only for single-file images without PREGAP, where disc LBA == file frame)
m = re.search(r"PASS: DAE lba=(\d+) nframes=(\d+) fnv1a=0x([0-9a-f]{8})", log)
if m:
    lba, nf, guest_hash = int(m.group(1)), int(m.group(2)), int(m.group(3), 16)
    cue_txt = open(cue_path, errors="replace").read()
    files = re.findall(r'FILE\s+"([^"]+)"\s+BINARY', cue_txt, re.I)
    if len(files) == 1 and "PREGAP" not in cue_txt.upper():
        with open(os.path.join(os.path.dirname(cue_path), files[0]), "rb") as bf:
            bf.seek(lba * 2352)
            raw = bf.read(nf * 2352)
        h = 2166136261
        for b in raw:
            h ^= b
            h = (h * 16777619) & 0xffffffff
        print(f"DAE VERIFY: guest=0x{guest_hash:08x} host_bin=0x{h:08x}")
        if h != guest_hash:
            print("ERROR: DAE PCM mismatch")
            sys.exit(1)
        print("DAE VERIFY: byte-for-byte match")
    else:
        print("DAE VERIFY: skipped (multi-file image or PREGAP)")

print("ALL HOST + GUEST CHECKS PASSED")
PY
