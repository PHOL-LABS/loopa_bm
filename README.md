# LoopABM — looper for BulkyMidi

LoopABM gives owners of MiniDexed-compatible BulkyMidi hardware an affordable
sampler with recording and looping capabilities, using their existing Raspberry
Pi, DAC, SH1106 display, buttons and encoder. It runs directly on Circle, without
Linux, and replaces the DX7 emulation with a four-track sampler/looper.

Recording currently captures the internal sampler output. Recording external
microphones or line inputs requires an ADC and an additional input adapter.

## Project identity and credits

LoopABM is an independent project, separate from **LOOPA by
[AFTERSOUND.TECH](https://aftersound.tech/) / [ferluht](https://github.com/ferluht)**.
Early [ferluht/loopa code](https://github.com/ferluht/loopa) served as a reference
for this implementation. Only a small amount of that code is reused in the
active firmware, including the Hermite sample interpolation; the sampler/looper
engine and Circle integration are largely new implementations.

LoopABM implements a much smaller set of functions than ferluht's LOOPA product.
It is not a replacement for the full instrument. **For the full LOOPA experience,
we recommend supporting ferluht and buying the official product when available
through [AFTERSOUND.TECH](https://aftersound.tech/).**

LoopABM is also **completely unrelated to [midiphy's LoopA](https://www.midiphy.com/)**.
The similar names do not imply any connection to that project.

The historical Linux source is preserved separately in `legacy/` for reference;
its optional Git submodules remain in `3rdparty/`. This archive is not the code
running on BulkyMidi. The firmware uses MiniDexed-PHL's boot/build approach and
SH1106 driver, with the BulkyMidi wiring supplied in `dexed_sh1106`. Existing
source attribution and GPL licensing are retained.

## Hardware

An adapted **LoopABM FP4 faceplate** is available with the current button labels
and centered LoopABM branding. See the [KiCad project, preview and fabrication files](hardware/faceplates/LoopABM%20FP4/README.md).

![LoopABM running on a Raspberry Pi 4 with BulkyMidi hardware and an SH1106 display](assets/loopabm-bulkymidi.png)

| Function | BCM GPIO / setting |
| --- | --- |
| I2S DAC | 18 BCLK, 19 LRCLK, 21 DATA; stereo 48 kHz |
| DAC control | I2C auto-probe, `DACI2CAddress=0`, matching supplied profile |
| SH1106 | I2C SDA 2 / SCL 3, address `0x3c`, 128 × 64 |
| Previous / Next | 22 / 23 |
| Back / Select | 27 / 17 |
| Encoder clock / data | 9 / 10 |
| DIN MIDI | UART0 RX 15 / TX 14, 31250 baud |
| USB MIDI | Class-compliant keyboard connected to Pi USB host |

Controls use pull-ups and close to ground. `config/loopa.ini` contains the
default wiring and display options. Buttons debounce for 20 ms; hold actions
use 400 ms. No encoder push switch is configured in the supplied hardware profile.
The firmware always uses I2S, with signed 24-bit samples in 32-bit words.

## Playing and looping

1. Connect a MIDI keyboard. Channels 1–4 play tracks 1–4; channels 5–16 play the
   selected track. Notes transpose each WAV around MIDI note 60. Up to 16 sample
   voices share the four tracks. CC7 changes track volume; CC120/123 stop notes.
2. Previous/Next browse pages. Turn the encoder to change the displayed value.
   Select performs the displayed action. Back toggles playback; holding Back
   stops all live notes. Hold Select to return to the Track page.
3. On Record, press Select to start transport and capture the selected track's
   live sampler output. Press again to finish. Repeated passes overdub.
   All four stereo tapes share a bar length and transport position. Other tracks
   keep playing while you record. Track selection is locked during recording.
4. Mute, track/master volume, click and delay have separate pages. Tempo is
   40–240 BPM; loop length is 1, 2, 4 or 8 bars, up to 32 seconds. Stop transport
   and clear **all recorded tapes** before changing tempo or length.
5. Choose a Project slot (1–8), then Select on Save project or Load project.
   Disk operations stop playback. Projects include all samples, tapes and mixer
   settings. Previous successful saves are retained as `.bak`; loading falls
   back to that backup if the main file is missing or invalid.
6. Clear tape requires holding Select on that page. This stops playback and
   erases the selected tape. The Audition page plays note 60 without a keyboard.

The bundled bank contains **32 sounds**: the original bowed bass, kick, snare
and closed hi-hat (001-004), plus **28 melodic instruments** (005-032). These
include grand/upright/FM pianos, harp, harpsichord, psalteries, strumstick,
kalimba, mallets, organs, woodwinds, brass and strings. The additions come from
the CC0 VCSL and VSCO 2 Community Edition libraries; exact sources, checksums
and license texts are included. See [the numbered sample list](samples/README.md).
All additions are prepared as PCM16 stereo at 48 kHz, with middle C mapped to
MIDI note 60, peak normalization, short fades and a maximum length of 7.9 seconds.

For an existing SD card, extract the melodic sample add-on ZIP at the card's
root; it supplies `samples/005.wav` through `032.wav` and `SAMPLES.txt`. The full
SD-card packager includes all 32 automatically. To create the add-on locally:

```sh
python3 scripts/sample_bank.py --addon dist/melodic-samples.zip
```

Add your own files named `samples/001.wav` through `128.wav` on
the SD card, choose a number on Sample, then Select to load it. Startup loads
001–004 into the four tracks. WAVs must be PCM16 or PCM24, mono or stereo,
8–192 kHz, at most 384,000 source frames (8 seconds at 48 kHz). Mono duplicates
to stereo; source sample rates are respected. Invalid files leave the current
sample intact. MIDI Start/Continue/Stop control transport; MIDI clock sync is
not implemented.

The supplied hardware profile configures an **output DAC**, with no ADC.
Recording therefore captures internal sampler audio. Microphone/line recording
requires an ADC and an additional input adapter.

## Build in Linux or WSL

Use an x86-64 Linux environment with Git, GNU Make, GCC/G++, curl, wget, xz,
Python 3 and zip. Run from this directory:

```sh
bash scripts/test.sh
bash scripts/toolchain.sh 64
RPI=3 bash build.sh
```

`RPI=1` targets Pi 1 / original Zero (32-bit), `2` Pi 2 (32-bit), `3` Pi 3 /
Zero 2 W (64-bit), `4` Pi 4/400 (64-bit), `5` Pi 5 (64-bit).
Install `bash scripts/toolchain.sh 32` for models 1/2. Both installers use Arm
GNU 13.3.Rel1 and verify SHA-256. `TOOLCHAIN_PREFIX` can select another compiler.

Builds fetch circle-stdlib v17.2 at `83efe0b4`, with its recorded Circle
`3bbfd6e3` and newlib `523c2e0f` revisions. These are pinned independently of
the supplied local reference folders; a clean checkout needs neither folder.
MiniDexed's additional short Circle override is not used. The WLAN nested
dependency is fetched because circle-stdlib builds it, but LoopABM does not enable
networking. No original Linux submodules are needed for the firmware build.

The default build directory is `build/`; `BUILD_ROOT=/tmp/loopa-build` is useful
in WSL because Linux filesystem builds are much faster than `/mnt/c` builds.
`JOBS=8` limits parallel compilation. A build root supports one target's library
configuration at a time; builds automatically clean libraries when switching
models. Do not build different targets concurrently in the same build root.
Kernels are kept separately in `build/rpi1` through `build/rpi5`.

`TOOLCHAIN_DIR` can point to a Linux-resident directory containing the extracted
Arm toolchain folders. To reproduce all CI compile jobs locally with the tools
already installed, run `bash scripts/verify-matrix.sh`. This uses a temporary
Linux build root, checks target switching, and copies all kernels back to `build/`.

For a Pi 4 SD card, also build its boot stub:

```sh
export PATH="$PWD/.cache/tools/arm-gnu-toolchain-13.3.rel1-x86_64-aarch64-none-elf/bin:$PATH"
make -C build/deps/circle-stdlib/libs/circle/boot armstub64
```

After building the required model(s):

```sh
python3 scripts/package.py
# For an artifact containing every supported model:
python3 scripts/package.py --output dist/all-models --require-all
```

Pass `--build-root` when using a custom build root. The packager downloads pinned
Raspberry Pi boot firmware, adds kernels/configuration/samples, and creates a ZIP
with a file checksum manifest. It refuses to overwrite an existing output
directory. Extract the ZIP's **contents** onto a FAT32 SD boot partition, then
boot BulkyMidi. This is a partition payload, not a raw disk image.

## Validation and limitations

Both builds retain the confirmed startup through the SH1106, including 500 ms
status pauses, a bounded framebuffer, HDMI hotplug settings and deferred tape
allocation. HDMI is optional; firmware continues to the primary SH1106 display
when no framebuffer is available. The shared startup and display code retain
`-Og`; the release sampler and subsequent control code use `-O3`.
`BUILD_TYPE=debug` extends the pauses through all initialization steps and adds
an HDMI heartbeat. See [DEBUG-BOOT.md](DEBUG-BOOT.md). `--build-type debug` selects
those kernels when packaging. Release and debug objects remain separate.

`.github/workflows/build.yml` runs sanitizer tests, compiles models 1–5 in
separate jobs and assembles release and diagnostic SD-card ZIPs only after all jobs pass.
It uploads artifacts without publishing releases. Local builds use the same
scripts. Test coverage includes sampler bounds, stereo, MIDI running status,
loop/overdub/mute, WAV formats, malformed files and project round trips.

Physical boot, DAC sound, display and control behavior require testing on the
actual BulkyMidi unit. Raspberry Pi 4 startup and SH1106 operation without HDMI
have been confirmed by the maintainer. Cross-compilation and host tests alone
do not establish other hardware results. LoopABM implements a limited
sampler/four-tape workflow. The historical Linux reference's XML project format,
effect racks, arpeggiator, scale tools, tape speed/reverse/pattern editing,
Arduino UI and networking remain archived in `legacy/` and are not implemented
in LoopABM.
The new `.lpa` format is not interchangeable with Linux Loopa XML projects.

Audio rendering uses no allocations, filesystem I/O or locks. The main loop
feeds a 2048-frame I2S queue (about 43 ms) and updates the OLED at 10 Hz over
400 kHz I2C. SD operations deliberately stop playback. Four maximum-size tapes
use about 47 MiB; loading a project temporarily holds both the old and new
projects so a failed load cannot destroy the current one.

GPL-3.0-or-later. SH1106/Circle/MiniDexed attribution is retained in source.
