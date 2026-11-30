#!/usr/bin/env python3
"""Check delivered kernels and the shared headless/display boot settings."""
import argparse
import hashlib
import json
from pathlib import Path
import zipfile

from package import KERNELS, ROOT


def verify(path):
    with zipfile.ZipFile(path) as archive:
        bad = archive.testzip()
        if bad:
            raise ValueError(f"ZIP CRC mismatch: {bad}")
        manifest = json.loads(archive.read("manifest.json"))
        kind = manifest["build_type"]
        if kind not in ("release", "debug"):
            raise ValueError(f"Unknown build type: {kind}")
        if manifest["boot_checkpoint_delay_ms"] != 500:
            raise ValueError("Startup checkpoint delays were removed")
        scope = "all" if kind == "debug" else "through_sh1106"
        if manifest["boot_checkpoint_delay_scope"] != scope:
            raise ValueError("Incorrect checkpoint delay scope")
        for name, digest in manifest["sha256"].items():
            if hashlib.sha256(archive.read(name)).hexdigest() != digest:
                raise ValueError(f"Payload checksum mismatch: {name}")
        # These used to differ between debug and release, breaking headless boot.
        for name in ("config.txt", "cmdline.txt", "loopa.ini"):
            if archive.read(name) != (ROOT / "config" / name).read_bytes():
                raise ValueError(f"Shared boot settings differ: {name}")
        for model in manifest["models"]:
            kernel = archive.read(KERNELS[model])
            banner = (b"LOOPA DIAGNOSTIC BOOT" if kind == "debug" else
                      b"LOOPA SYNTH BOOT - 500 ms through SH1106")
            for marker in (banner, b"HDMI unavailable; continuing to SH1106", b"SH1106 display"):
                if marker not in kernel:
                    raise ValueError(f"Missing startup marker in Pi {model}: {marker!r}")
            if (b"RUN cycles=" in kernel) != (kind == "debug"):
                raise ValueError(f"Wrong diagnostic variant for Pi {model}")
        count = sum(name.startswith("samples/") and name.endswith(".wav")
                    for name in archive.namelist())
        if count != manifest["sample_count"] or count != 32:
            raise ValueError("Incomplete sample bank")
    print(f"PASS: {kind} package, models {manifest['models']}, shared headless boot, hashes, 32 WAVs")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    verify(parser.parse_args().archive)
