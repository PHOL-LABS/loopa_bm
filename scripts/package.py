#!/usr/bin/env python3
"""Create a FAT-partition payload. Never writes to a device or SD card."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import urllib.request
import zipfile
from sample_bank import copy_bank, validated_bank

ROOT = Path(__file__).resolve().parents[1]
FIRMWARE = "bc7f439c234e19371115e07b57c366df59cc1bc7"
KERNELS = {1: "kernel.img", 2: "kernel7.img", 3: "kernel8.img",
           4: "kernel8-rpi4.img", 5: "kernel_2712.img"}
BOOT = ("LICENCE.broadcom", "COPYING.linux", "bootcode.bin", "start.elf", "fixup.dat",
        "start4.elf", "fixup4.dat", "start_cd.elf", "fixup_cd.dat", "start4cd.elf",
        "fixup4cd.dat", "bcm2710-rpi-zero-2-w.dtb", "bcm2711-rpi-4-b.dtb",
        "bcm2711-rpi-400.dtb", "bcm2711-rpi-cm4.dtb", "bcm2712-rpi-5-b.dtb",
        "bcm2712d0-rpi-5-b.dtb", "bcm2712-rpi-500.dtb", "bcm2712-rpi-cm5-cm5io.dtb",
        "bcm2712-rpi-cm5l-cm5io.dtb", "overlays/bcm2712d0.dtbo")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-root", type=Path, default=ROOT / "build")
    parser.add_argument("--output", type=Path, default=ROOT / "dist/sdcard")
    parser.add_argument("--require-all", action="store_true")
    parser.add_argument("--build-type", choices=("release", "debug"), default="release")
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        raise SystemExit(f"Output already exists; choose a new directory: {output}")
    found = {}
    suffix = "-debug" if args.build_type == "debug" else ""
    for model, name in KERNELS.items():
        kernel = args.build_root / f"rpi{model}{suffix}" / name
        if kernel.is_file() and kernel.stat().st_size > 1024:
            found[model] = kernel
        elif args.require_all:
            raise SystemExit(f"Missing kernel: {kernel}")
    if not found:
        raise SystemExit("No built Loopa kernels found")
    bank = validated_bank()
    if 4 in found:
        stub = args.build_root / "deps/circle-stdlib/libs/circle/boot/armstub8-rpi4.bin"
        if not stub.is_file():
            raise SystemExit(f"Build the Pi 4 armstub before packaging: {stub}")
    output.mkdir(parents=True)
    cache = ROOT / ".cache/firmware" / FIRMWARE
    for filename in BOOT:
        local = cache / filename
        if not local.is_file() or local.stat().st_size == 0:
            local.parent.mkdir(parents=True, exist_ok=True)
            url = f"https://raw.githubusercontent.com/raspberrypi/firmware/{FIRMWARE}/boot/{filename}"
            with urllib.request.urlopen(url, timeout=90) as response:
                data = response.read()
            if not data:
                raise RuntimeError(f"Empty download: {url}")
            local.write_bytes(data)
        target = output / filename
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(local, target)
    for kernel in found.values():
        shutil.copyfile(kernel, output / kernel.name)
    if 4 in found:
        shutil.copyfile(stub, output / stub.name)
    # Both variants use the boot/display settings confirmed on BulkyMidi.
    for filename in ("config.txt", "cmdline.txt", "loopa.ini"):
        shutil.copyfile(ROOT / "config" / filename, output / filename)
    shutil.copyfile(ROOT / "DEBUG-BOOT.md", output / "DEBUG-BOOT.md")
    copy_bank(output, bank)
    (output / "projects").mkdir()
    # Keep the projects directory present after zip extraction.
    (output / "projects/README.txt").write_text("Loopa project slots are saved here.\n")
    shutil.copyfile(ROOT / "LICENSE", output / "LICENSE")
    shutil.copyfile(ROOT / "README.md", output / "README.md")
    (output / "assets").mkdir()
    shutil.copyfile(ROOT / "assets/loopabm-bulkymidi.png", output / "assets/loopabm-bulkymidi.png")
    manifest = {
        "project": "Loopa Synth / BulkyMidi", "models": list(found),
        "build_type": args.build_type,
        "boot_checkpoint_delay_ms": 500,
        "boot_checkpoint_delay_scope": "all" if args.build_type == "debug" else "through_sh1106",
        "sample_count": len(bank["samples"]),
        "commit": subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip(),
        "working_tree_dirty": bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT)),
        "circle_stdlib": "83efe0b460555910878476fdcdbccbc185c92408",
        "circle": "3bbfd6e31a64e5891aa12d479b2d795bfa6b1ec4",
        "firmware": FIRMWARE,
        "sha256": {p.relative_to(output).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()
                   for p in sorted(output.rglob("*")) if p.is_file()},
    }
    (output / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
    archive = output.with_suffix(".zip")
    if archive.exists():
        raise SystemExit(f"Archive already exists: {archive}")
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for p in sorted(output.rglob("*")):
            if p.is_file():
                z.write(p, p.relative_to(output))
    # Read the delivered archive, rather than checking only the staging files.
    with zipfile.ZipFile(archive) as z:
        for filename, digest in manifest["sha256"].items():
            if hashlib.sha256(z.read(filename)).hexdigest() != digest:
                raise RuntimeError(f"Archive checksum mismatch: {filename}")
    print(f"Packaged models {list(found)}: {archive}")


if __name__ == "__main__":
    main()
