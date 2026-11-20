#!/bin/bash
# Build tests/out/initramfs.cpio.gz: busybox + the cdda_probe binary + the kernel
# modules needed to see an IDE (pc) or AHCI (q35) CD-ROM as /dev/sr0.
# Needs: gcc with -m32 support (no 32-bit libc required), unsquashfs, cpio, gzip.
set -euo pipefail

DIR="$(cd "$(dirname "$0")" && pwd)"
G="$DIR/guest"
OUT_DIR="$DIR/out"
WORK="$OUT_DIR/initramfs-root"

for f in busybox-i686 modloop-lts; do
    [ -f "$G/$f" ] || { echo "missing $G/$f: run ./fetch-deps.sh first"; exit 1; }
done
command -v unsquashfs >/dev/null || { echo "unsquashfs needed (squashfs-tools)"; exit 1; }

mkdir -p "$OUT_DIR"
rm -rf "$WORK"
mkdir -p "$WORK"/{bin,sbin,dev,proc,sys,mnt,lib/modules}

# 32-bit freestanding probe binary (raw syscalls, no libc)
gcc -m32 -nostdlib -fno-builtin -fno-stack-protector -fno-pie -no-pie -O2 -Wall \
    -o "$WORK/bin/cdda_probe" "$DIR/cdda_probe.c"

cp "$G/busybox-i686" "$WORK/bin/busybox"
chmod +x "$WORK/bin/busybox"
for cmd in sh mount umount ls cat echo sleep poweroff insmod modprobe mknod mkdir dmesg; do
    ln -s busybox "$WORK/bin/$cmd"
done

# Modules, in load order. Paths inside modloop carry the kernel version, so match by glob.
MODS=(scsi_common scsi_mod cdrom sr_mod libata ata_piix libahci ahci isofs)
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
unsquashfs -q -d "$T/sq" "$G/modloop-lts" \
    'modules/*/kernel/drivers/scsi/scsi_common.ko*' \
    'modules/*/kernel/drivers/scsi/scsi_mod.ko*' \
    'modules/*/kernel/drivers/scsi/sr_mod.ko*' \
    'modules/*/kernel/drivers/cdrom/cdrom.ko*' \
    'modules/*/kernel/drivers/ata/libata.ko*' \
    'modules/*/kernel/drivers/ata/ata_piix.ko*' \
    'modules/*/kernel/drivers/ata/libahci.ko*' \
    'modules/*/kernel/drivers/ata/ahci.ko*' \
    'modules/*/kernel/fs/isofs/isofs.ko*' >/dev/null
for m in "${MODS[@]}"; do
    f="$(find "$T/sq" -name "$m.ko*" | head -1)"
    if [ -z "$f" ]; then
        echo "note: $m not found as a module (built into the kernel?)"
        continue
    fi
    case "$f" in
        *.ko.gz)  gzip -dc "$f" > "$WORK/lib/modules/$m.ko" ;;
        *.ko.xz)  xz -dc "$f" > "$WORK/lib/modules/$m.ko" ;;
        *.ko.zst) zstd -qdc "$f" > "$WORK/lib/modules/$m.ko" ;;
        *)        cp "$f" "$WORK/lib/modules/$m.ko" ;;
    esac
done

cat > "$WORK/init" <<'INIT'
#!/bin/sh
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev 2>/dev/null || true

for m in scsi_common scsi_mod cdrom sr_mod libata ata_piix libahci ahci isofs; do
    [ -f /lib/modules/$m.ko ] && insmod /lib/modules/$m.ko 2>/dev/null
done

# Wait up to 3 s for /dev/sr0
i=0
while [ ! -b /dev/sr0 ] && [ $i -lt 30 ]; do
    sleep 0.1
    i=$((i + 1))
done

if [ ! -b /dev/sr0 ]; then
    echo "FAIL: /dev/sr0 did not appear"
    dmesg | tail -n 30
    poweroff -f
fi

echo "=== CDDA PROBE START ==="
/bin/cdda_probe /dev/sr0
RC=$?
echo "=== CDDA PROBE EXIT=$RC ==="

poweroff -f
INIT
chmod +x "$WORK/init"

(cd "$WORK" && find . -print0 | cpio --null -o --format=newc 2>/dev/null | gzip -9 > "$OUT_DIR/initramfs.cpio.gz")
echo "built $OUT_DIR/initramfs.cpio.gz"
