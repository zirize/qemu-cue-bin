#!/bin/bash
# Download the guest pieces the Linux test needs. They are not kept in the repository.
#   vmlinuz-lts    Alpine x86 (32-bit) netboot kernel
#   busybox-i686   static busybox, the only userland in the initramfs
#   modloop-lts    module squashfs for the same kernel (ATA/AHCI/SCSI/CD-ROM/ISO9660 modules)
set -euo pipefail
G="$(cd "$(dirname "$0")" && pwd)/guest"
ALPINE="https://dl-cdn.alpinelinux.org/alpine/v3.21/releases/x86/netboot"
BB="https://busybox.net/downloads/binaries/1.35.0-i686-linux-musl/busybox"

mkdir -p "$G"
cd "$G"
[ -f vmlinuz-lts  ] || { echo "fetching kernel..."; curl -fsS -o vmlinuz-lts "$ALPINE/vmlinuz-lts"; }
[ -f busybox-i686 ] || { echo "fetching busybox..."; curl -fsS -o busybox-i686 "$BB"; chmod +x busybox-i686; }
[ -f modloop-lts  ] || { echo "fetching modloop (about 170 MB)..."; curl -fsS -o modloop-lts "$ALPINE/modloop-lts"; }
ls -la vmlinuz-lts busybox-i686 modloop-lts
echo "next: ./build-initramfs.sh"
