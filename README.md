# qemu-cue-bin

📄 Project page: **[CUE/BIN audio CDs in QEMU: CD-DA for ide-cd, digital and analog](https://zirize.github.io/qemu-cue-bin/)** · More projects: **[zirize.github.io](https://zirize.github.io/)**

**QEMU cannot play the audio tracks of a game CD.** Upstream `ide-cd` only knows
2048-byte data sectors: a `.cue` file is opened as if it were raw disc data, and even a
correct data track leaves the music missing. The CD music of Quake, MechWarrior 2 or The Secret of Monkey Island is silent, and the
Windows CD Player reports no disc. Upstream QEMU's ATAPI emulation has no notion of
audio tracks: no `PLAY AUDIO`, no `READ CD` for 2352-byte sectors, no sub-channel.

These three patches add both halves of CD audio to `ide-cd` (`hw/ide/atapi.c`):

- **Native `.cue`/`.bin` images**: single or split `.bin` files, `MODE1/2048`,
  `MODE1/2352`, `MODE2/2048`, `MODE2/2336`, `MODE2/2352`, `AUDIO`, `INDEX 00/01`,
  `PREGAP`/`POSTGAP`.
- **Digital audio extraction (DAE)**: `READ TOC` (formats 0/1/2), `READ CD` and
  `READ CD MSF` returning 2352-byte PCM sectors, `READ DISC INFORMATION`, and the
  `CD-DA` / `CD-DA Accurate` bits in the capabilities page (`MODE SENSE 0x2A`).
- **Analog playback**: `PLAY AUDIO (10)`, `PLAY AUDIO (12)`, `PLAY AUDIO MSF`,
  `PAUSE/RESUME`, `STOP`, `READ SUB-CHANNEL`, `READ HEADER` and the volume page
  (`MODE SENSE/SELECT 0x0E`), rendered through a QEMU `audiodev` — the emulated
  equivalent of the cable from the drive to the sound card.

Plain `.iso` images take the unmodified upstream path.

## Why both paths

Which path a guest uses depends on the OS and its sound driver, not on the user:

| Guest OS / audio driver | Digital CD Audio (DAE) | Analog (`PLAY AUDIO`) | Notes |
|---|---|---|---|
| **DOS (MSCDEX)** | not available | **works** | No DAE stack in the OS; games send `PLAY AUDIO`. |
| **Windows 95** | not available | **works** | No `redbook.sys` / WDM audio; analog only. |
| **Windows 98 SE + Sound Blaster (VxD driver, e.g. SB16)** | not available | **works** | VxD drivers have no WDM mixer path, so the Digital CD Audio checkbox is greyed out. Analog is required. |
| **Windows 98 SE + WDM driver (e.g. AC97)** | works (opt-in) | works (default) | Digital follows the Windows master volume; some old games keep better timing on analog. |
| **Windows XP** | **works** (recommended) | works | Digital follows master volume and mute, and enables Windows Media Player visualisation and ripping. |

The DOS, Windows 95 and Sound Blaster rows follow from how those drivers work; the guests
actually run are listed under [Tested on](#tested-on).

## Usage

Apply the patches to QEMU and build:

```bash
git clone https://gitlab.com/qemu-project/qemu.git
cd qemu
git checkout -b cue-bin v11.2.0
git am /path/to/qemu-cue-bin/patches/000[1-3]-*.patch
./configure --target-list=i386-softmmu --enable-pipewire   # or your host audio backend
ninja -C build
```

Point the CD-ROM at the `.cue` file. Referenced `.bin` files are found relative to the
`.cue` (case-insensitive, Windows backslashes stripped):

```bash
./build/qemu-system-i386 -enable-kvm -M pc -m 512 \
  -audiodev pipewire,id=pw0 \
  -device AC97,audiodev=pw0 \
  -hda win98.qcow2 \
  -cdrom /path/to/game.cue
```

- With exactly one `-audiodev`, `ide-cd` attaches to it automatically. With several,
  choose one: `-global ide-cd.audiodev=pw0`.
- Without any audio backend, playback still advances in real time (75 frames/s), so
  games waiting for a track to end do not hang.
- Changing discs from the monitor works: `change ide1-cd0 /path/to/next.cue`. On
  Windows 98 SE, `eject` first and wait about 1.5 s before `change`; otherwise Explorer
  can consume the media-change notification before CD Player polls, and CD Player keeps
  showing the old disc.

## Windows XP: "Enable digital CD audio" says the device does not support it

If an **existing** XP VM was installed or booted on an unpatched QEMU, ticking
**Enable digital CD audio for this CD-ROM device** (Device Manager → *DVD/CD-ROM drives*
→ *QEMU DVD-ROM* → Properties) fails with an unsupported-device error, even on the
patched QEMU.

**Cause.** On the first boots, `redbook.sys` saw the `CD-DA` bit clear in
`MODE SENSE 0x2A` and cached that result:

```text
HKLM\SYSTEM\CurrentControlSet\Control\Class\{4D36E965-E325-11CE-BFC1-08002BE10318}\0000\DigitalAudio
    CDDASupported = 0
    CDDAAccurate  = 0
```

XP never re-probes on its own, so the stale cache wins. (`0000` is the drive's class
instance; it may be another number.)

**Fix, either one:**

1. **Re-detect the drive (recommended).** Device Manager → right-click *QEMU DVD-ROM*
   → **Uninstall** → **Action → Scan for hardware changes** (or reboot). Then tick the
   checkbox again.
2. **Clear the cache.** Delete the `DigitalAudio` subkey above, or set both values to
   `1`, and reboot.

New XP installs on the patched QEMU are not affected.

## Tests

`tests/` boots a minimal Linux guest that drives the CD-ROM through the kernel's CD
ioctls and checks every path: TOC, the ISO9660 data track, a DAE read compared byte for
byte with the host `.bin`, the volume page, and analog `PLAY AUDIO MSF` with
sub-channel status through playing → paused → playing → completed, while the host
captures the analog output with the `wav` audiodev and checks it is not silent.

```bash
cd tests
./fetch-deps.sh            # Alpine x86 kernel + modloop, static busybox (not stored here)
python3 make-test-disc.py  # synthetic disc: ISO9660 data track + 20 s tone audio track
QEMU=/path/to/qemu/build/qemu-system-i386 ./run-linux-test.sh "" pc    # IDE
QEMU=/path/to/qemu/build/qemu-system-i386 ./run-linux-test.sh "" q35   # AHCI
```

Any `.cue` can replace the synthetic disc as the first argument. Needs `gcc` with
`-m32`, `unsquashfs`, `cpio`, and `xorriso` or `genisoimage`.

Design notes and the traps found while writing this are in
[`docs/architecture.md`](docs/architecture.md).

## Tested on

Ubuntu 26.04 with KVM. The patches are against QEMU 11.2.0; the added code is the same as
in the earlier version for 11.1.50, where the longer Windows runs were done.

- QEMU 11.2.0: the test above passes on `pc` (IDE) and `q35` (AHCI), with the synthetic disc and
  with real mixed-mode game rips (an 11-track one, and a 25-track one with `PREGAP` and
  `INDEX 00`), and so do QEMU's own `ide-test`, `ahci-test` and `cdrom-test`. Data reads
  from a plain `.iso` are correct.
- QEMU 11.2.0, combined build (see below): Windows 98 SE and Windows XP play audio CDs.
  Changing the disc from the monitor works too.
- QEMU 11.1.50, Windows 98 SE (`pc`, AC97 with its WDM driver): the four game CDs (Quake,
  MechWarrior 2, The Secret of Monkey Island with its `PREGAP`, and one more) recognised
  as audio discs and played by CD Player on the analog path, including disc changes
  from the monitor.
- QEMU 11.1.50, Windows XP (`q35`, AC97): Digital CD Audio enabled after the registry fix above, and
  audio CDs played through it.
- Not run: DOS, Windows 95, and Sound Blaster drivers.
- On 11.2.0 the three patches also apply cleanly together with
  [qemu-wayland-scaler](https://github.com/zirize/qemu-wayland-scaler) and
  [qemu-parallel-port-freeze](https://github.com/zirize/qemu-parallel-port-freeze);
  the combined build is described at
  [zirize.github.io/qemu-retro-patches](https://zirize.github.io/qemu-retro-patches/).

## Status

Not submitted upstream. QEMU does not take
[large contributions written mostly with AI tools](https://www.qemu.org/docs/master/devel/llm-usage.html),
and these patches were written with Claude. They are offered as-is. The patches are
against QEMU and carry QEMU's licence (GPL-2.0-or-later); see [`LICENSE`](LICENSE).
