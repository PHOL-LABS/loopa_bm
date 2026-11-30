# Diagnostic boot for BulkyMidi

Extract **all contents** of the new release or diagnostic ZIP into the root of the SD card's
FAT32 boot partition, replacing the previous Loopa files. The ZIP is a partition
payload, not a disk image to flash. Keep `config.txt`, `cmdline.txt`, the kernel
images and boot firmware at the root, not inside a `sdcard-debug` directory.
The standard CI packages contain kernels for Pi 1/Zero, 2, 3/Zero 2 W, 4/400 and 5.
A Pi 4-only package contains `kernel8-rpi4.img` and its boot stub.

The SH1106 is the primary display; HDMI is optional. For HDMI diagnostics,
connect and turn on the monitor before powering the Pi. On boards with two
HDMI ports, use HDMI0 (nearest the power connector). Both variants retain
a one-second firmware delay, enable the firmware splash, and request HDMI on
Pi 1-4 even without hotplug detection. Pi 5 HDMI diagnostics need a connected
monitor; SH1106 operation can continue without one.
Keep the existing BulkyMidi wiring and DAC connected.
The shared `cmdline.txt` requests a bounded 1024x768 Circle framebuffer and full
Circle log verbosity, rather than allocating a display's native 4K framebuffer.

When HDMI is available, the first text is `LOOPA SYNTH BOOT` in release or
`LOOPA DIAGNOSTIC BOOT` in debug, followed by the compiled
Pi target, bitness, detected board and build time. Each numbered checkpoint
prints `START` **before** touching that subsystem and then `OK`, `WARN` or `FAIL`.
Release retains the working 500 ms pauses through checkpoint 10's SH1106 `OK`.
Debug pauses after every status through checkpoint 24; hardware initialization
may take additional time. Allow about 15 seconds for release, 30 for debug.
The Pi 4 diagnostic image has been reported to reach the SH1106 without HDMI.

| Checkpoint | Initialization |
| --- | --- |
| 01 | Interrupts (must precede Circle's REALTIME terminal; ACT on) |
| 02-04 | HDMI framebuffer, HDMI logger, timer |
| 05-07 | SD controller, FAT mount (numeric FatFs result), `loopa.ini` |
| 08-10 | GPIO interrupts, I2C, SH1106 (address and I2C error on failure) |
| 11 | CPU clock / cooling controller |
| 12-15 | Buttons/encoder, DIN MIDI, USB host, console/stdio |
| 16 | Large sampler/tape buffers, allocated only after diagnostics are ready |
| 17-20 | Each of `samples/001.wav` through `004.wav` separately |
| 21-23 | I2S DAC object, audio queue, audio start |
| 24 | Main loop (`RUN`), followed by the normal OLED controls |

In debug, an HDMI `RUN cycles=... audio=active` heartbeat updates each second.
A changing counter confirms that the main loop continues to run.

From checkpoint 10 onward the SH1106 also shows the checkpoint number, name,
status and short detail on four rows. HDMI retains the more detailed scrolling
history. Logs never use the DIN MIDI UART. The audio queue is serviced during
the final pauses so the diagnostic delays do not deliberately starve playback.

A failed required step leaves `FAIL` visible and halts. A stuck driver leaves
`START` as the last application checkpoint; a Circle panic may add its own
message. Missing configuration or WAVs generate warnings and startup continues,
matching the normal firmware's fallback behavior. If an OLED transfer fails
during the checkpoints after initialization, mirroring stops and HDMI reports
the error. A SH1106 I2C
error of -2 means NACK; check power, SDA/SCL, address and the common ground.

Record the Pi model and the last numbered line/status (a photo of HDMI helps).
When an attached HDMI monitor shows no application banner, failure may precede these checkpoints: firmware
loading, kernel selection, early Circle startup, HDMI setup, or a constructor.
Two ACT flashes mean interrupt initialization returned failure. A failed HDMI
framebuffer now generates a warning and continues toward the SH1106; a null
console provides stdio without HDMI. Required failures before either display is
ready blink the ACT LED once per checkpoint number. A stuck HDMI initialization
cannot print its own error. Checkpoint 01's success is printed retrospectively
once HDMI is ready.
This firmware does not diagnose the GPU/EEPROM bootloader before Circle runs.

To build and package locally in Linux/WSL:

```sh
# Install both toolchain sizes first for a complete five-model package.
BUILD_TYPE=debug bash scripts/verify-matrix.sh
python3 scripts/package.py --build-type debug --require-all --output dist/sdcard-debug
# A single target, using the normal build directory:
BUILD_TYPE=debug RPI=3 bash build.sh
```

Both variants compile the entry point, shared startup and SH1106 driver with
`-Og`. Release compiles the sampler and subsequent hardware/control code with
`-O3`; debug uses `-Og` throughout and defines `LOOPA_BOOT_DEBUG`. The libraries
use the same platform configuration in both variants.
Debug objects/images live in `build/rpiN-debug`, release in `build/rpiN`.
Use a fresh output directory if an earlier package already exists. CI builds
and packages both variants; physical boot still needs testing on the hardware.
