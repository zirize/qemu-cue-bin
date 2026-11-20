# Architecture and Measured Traps

## Patch Series

Against upstream QEMU `5f664cd37a` (11.1.50), in `patches/`:

1. `0001-hw-ide-add-CUE-BIN-and-CD-DA-DAE-analog-audio-suppor.patch` — core `.cue`/`.bin` parser (`hw/ide/cdrom-cue.{h,c}`), DAE (`READ TOC`, `READ CD`, `READ CD MSF`, `READ DISC INFORMATION`, `MODE SENSE 0x2A`), analog playback (`PLAY AUDIO 10/12/MSF`, `PAUSE/RESUME`, `STOP`, `READ SUB-CHANNEL`, `READ HEADER`, `MODE SENSE/SELECT 0x0E` -> QEMU `AudioBackend`).
2. `0002-hw-ide-always-emit-MSF-in-READ-TOC-Format-2-Full-TOC.patch` — MMC-3 Table 422 compliance for Full TOC.
3. `0003-hw-ide-reset-CD-DA-audio-playback-state-on-media-cha.patch` — `cdrom_audio_reset()` on media change/eject.

Plain `.iso` images keep `s->cue == NULL` and use the unmodified upstream QEMU path.

## CUE/BIN Sector and LBA Mapping

- Supported modes: `AUDIO` (2352B, offset 0, ctrl `0x10`), `MODE1/2048` (2048B, offset 0, ctrl `0x14`), `MODE1/2352` (2352B, offset 16, ctrl `0x14`), `MODE2/2048` (2048B, offset 0, ctrl `0x14`), `MODE2/2336` (2336B, offset 8, ctrl `0x14`), `MODE2/2352` (2352B, offset 24, ctrl `0x14`).
- `PREGAP` / `POSTGAP` insert virtual silent/zero sectors not stored in the `.bin` file, shifting subsequent disc LBAs (`Monkey Island.cue` Track 02 `PREGAP 00:04:00` = +300 frames). `INDEX 00` is stored inside the `.bin` file and does not add virtual sectors; TOC reports `INDEX 01`.
- Referenced `.bin` filenames are resolved relative to the `.cue` directory with a case-insensitive directory scan fallback and Windows backslash stripping.

## Audio Output Routing

- `ide-cd` exposes `DEFINE_AUDIO_PROPERTIES(IDEDrive, dev.audio_be)` (`audiodev=<id>`).
- If unset (e.g. `-cdrom` without `-global ide-cd.audiodev=...`), `cdrom_audio_resolve_be()` auto-attaches to a single configured `TYPE_AUDIO_BACKEND` (such as `-audiodev pipewire,id=pw0`).
- Voice format is 44100 Hz, 2ch, `AUDIO_FORMAT_S16`, `big_endian = false`. When no audio backend exists, playback LBA advances via `QEMU_CLOCK_REALTIME` at 75 frames/sec.
- Why both DAE and Analog paths are required:
  - **DOS / Windows 95**: No OS-level Digital CD Audio (`redbook.sys`) stack; CD-DA playback relies exclusively on ATAPI `PLAY AUDIO` (Analog).
  - **Windows 98SE with Sound Blaster (VxD drivers such as SB16)**: Digital CD Audio requires WDM audio drivers (`redbook.sys` + KMixer), so SB/VxD guests cannot enable Digital CD Audio and rely on Analog `PLAY AUDIO`. Only Win98SE with WDM audio (e.g. AC97) can optionally enable DAE.
  - **Windows XP**: Supports DAE natively via `redbook.sys` (mixes through Windows master volume / mute and supports WMP visualizations/ripping), as well as Analog fallback.

## Measured Traps

- **2026-11-19 — `ide_is_pio_out()` aborts on `-M pc` PIO `MODE SELECT`**: `hw/ide/core.c:ide_is_pio_out()` explicitly enumerates every valid `s->end_transfer_func` and calls `abort()` otherwise. Adding a PIO data-out ATAPI handler (`ide_atapi_mode_select_pio_end`) requires adding it to both `ide_is_pio_out()` (returning `false`) and `transfer_end_table[]`.
- **2026-11-19 — `READ CD (0xBE)` on CD-DA tracks**: Per MMC-3 Table 255, any non-zero main-channel selection (including `0x10` User Data, which Windows `redbook.sys` and Linux `CDROMREADAUDIO` send) must return 2352 bytes/sector on audio tracks, not 2048.
- **2026-11-19 — `READ TOC (0x43)` format byte & Format 2 MSF**: Format may be in `buf[2] & 0x0f` (MMC-2+) or `buf[9] >> 6` (legacy SFF-8020); check `buf[2] & 0x0f` first and fall back to `buf[9] >> 6`. Format 2 (Full TOC) always encodes `PMIN/PSEC/PFRAME` in MSF regardless of CDB `msf`.
- **2026-11-19 — Win98SE hot-swap race without `eject`**: HMP `change` re-closes the tray in <1 ms and relies on 2-command `s->cdrom_changed` (`NOT_READY` -> `UNIT_ATTENTION`). If Explorer/`cdfs.vxd` consumes both before `cdplayer.exe`/`mcicda.drv` polls, My Computer updates the label but CD Player fails to recognize the new audio CD. Fix: `cdrom_audio_reset()` in QEMU on media change on the QEMU side; on the host side, send `eject` and wait about 1.5 s before `change`.
- **2026-11-19 — Windows XP `redbook.sys` Digital CD Audio registry cache**: Existing Windows XP VMs that previously booted on unpatched QEMU cache `CDDASupported = 0` and `CDDAAccurate = 0` under `HKLM\SYSTEM\CurrentControlSet\Control\Class\{4D36E965-E325-11CE-BFC1-08002BE10318}\<instance>\DigitalAudio`. Even after upgrading to the patched QEMU (which sets both `CD-DA` and `CD-DA Accurate` bits in `MODE SENSE 0x2A`), `storprop.dll` reads the stale cache and rejects enabling Digital CD Audio. Fix: uninstall `QEMU DVD-ROM` in Device Manager and scan for hardware changes (or reboot), or clear the `DigitalAudio` registry key so `redbook.sys` re-probes `MODE SENSE 0x2A`.
- **2026-11-19 — Linux test harness serial output**: Use `-serial file:<log>` rather than `-serial stdio` piped to `tee` in non-TTY shells, and load `scsi_common.ko` before `scsi_mod.ko`/`libata.ko` (`tests/build-initramfs.sh`).
