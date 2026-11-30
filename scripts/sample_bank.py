#!/usr/bin/env python3
"""Validate and package Loopa's checked-in, numbered sample bank."""
import argparse
from array import array
import hashlib
import json
from pathlib import Path
import shutil
import sys
import wave
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BANK = ROOT / "samples"


def validated_bank():
    catalog = json.loads((BANK / "catalog.json").read_text())
    samples = catalog["samples"]
    if [item["number"] for item in samples] != list(range(1, 33)):
        raise ValueError("Expected 32 uniquely numbered samples, 001 through 032")
    for item in samples:
        path = (ROOT / item["file"]).resolve()
        if not path.is_relative_to(ROOT):
            raise ValueError(f"Sample is outside project: {path}")
        data = path.read_bytes()
        if hashlib.sha256(data).hexdigest() != item["sha256"]:
            raise ValueError(f"Sample checksum mismatch: {path}")
        with wave.open(str(path), "rb") as wav:
            channels, width, rate, frames, compression, _ = wav.getparams()
            if not (channels in (1, 2) and width in (2, 3) and 8000 <= rate <= 192000
                    and 4 <= frames <= 384000 and compression == "NONE"):
                raise ValueError(f"WAV exceeds firmware limits: {path}")
            if item["number"] >= 5:
                if (channels, width, rate, item["root_note"]) != (2, 2, 48000, 60):
                    raise ValueError(f"Unexpected melodic sample format: {path}")
                pcm = array("h", wav.readframes(frames))
                if sys.byteorder != "little":
                    pcm.byteswap()
                if not 1000 < max(map(abs, pcm)) <= 23200 or any(pcm[:2]) or any(pcm[-2:]):
                    raise ValueError(f"Silent, clipping or unfaded melodic sample: {path}")
                if item["license"] != "CC0-1.0":
                    raise ValueError(f"Unexpected melodic sample license: {path}")
    for library in catalog["libraries"]:
        if not (BANK / "licenses" / f"{library}-CC0.txt").is_file():
            raise ValueError(f"Missing {library} license")
    return catalog


def sample_list(catalog):
    lines = ["LOOPA SYNTH SAMPLE BANK - 32 SOUNDS", "",
             "001-004: original Loopa resources. 005-032: added melodic instruments.",
             "New melodic samples are tuned to MIDI note 60 (middle C).",
             "Choose a track, browse to Sample, turn the encoder to a number,",
             "and press Select. Higher/lower MIDI notes transpose the sample.", ""]
    for item in catalog["samples"]:
        duration = f" ({item['seconds']:.2f}s)" if "seconds" in item else ""
        lines.append(f"{item['number']:03}.wav  {item['name']}{duration}")
    lines += ["", "NEW SAMPLE CREDITS / LICENSES",
              "005-023: VCSL, Versilian Studios LLC and contributors, CC0 1.0.",
              "024-032: VSCO 2 Community Edition, Sam Gossner and Simon Dalzell;",
              "sample editing by Elan Hickler / Soundemote, CC0 1.0.",
              "https://github.com/sgossner/VCSL",
              "https://github.com/sgossner/VSCO-2-CE",
              "See samples/catalog.json for exact recordings, revisions, hashes",
              "and processing; license texts are in samples/licenses/.",
              "The CC0 notices apply to 005-032; 001-004 remain original resources.", ""]
    return "\n".join(lines)


def copy_bank(output, catalog):
    destination = output / "samples"
    destination.mkdir(parents=True, exist_ok=True)
    for item in catalog["samples"]:
        shutil.copyfile(ROOT / item["file"], destination / f"{item['number']:03}.wav")
    shutil.copyfile(BANK / "catalog.json", destination / "catalog.json")
    shutil.copyfile(BANK / "README.md", destination / "README.md")
    shutil.copytree(BANK / "licenses", destination / "licenses")
    (output / "SAMPLES.txt").write_text(sample_list(catalog), encoding="utf-8")


def addon(archive, catalog):
    if archive.exists():
        raise ValueError(f"Archive already exists: {archive}")
    archive.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for item in catalog["samples"]:
            if item["number"] >= 5:
                z.write(ROOT / item["file"], f"samples/{item['number']:03}.wav")
        z.write(BANK / "catalog.json", "samples/catalog.json")
        z.write(BANK / "README.md", "samples/README.md")
        for file in sorted((BANK / "licenses").glob("*.txt")):
            z.write(file, "samples/licenses/" + file.name)
        z.writestr("SAMPLES.txt", sample_list(catalog))
    with zipfile.ZipFile(archive) as z:
        for item in catalog["samples"]:
            if item["number"] >= 5:
                data = z.read(f"samples/{item['number']:03}.wav")
                if hashlib.sha256(data).hexdigest() != item["sha256"]:
                    raise ValueError("Add-on archive checksum mismatch")
    print(f"Created {archive}: 28 melodic additions, with credits and sample list")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--list", action="store_true", help="Print absolute WAV paths for the native loader test")
    mode.add_argument("--addon", type=Path, help="Create an SD-card overlay ZIP containing additions 005-032")
    args = parser.parse_args()
    catalog = validated_bank()
    if args.list:
        for item in catalog["samples"]:
            print(ROOT / item["file"])
    elif args.addon:
        addon(args.addon, catalog)
    else:
        print("PASS: 32 sample hashes/formats; 28 melodic additions, PCM16 stereo 48 kHz, faded and within RAM limits")


if __name__ == "__main__":
    main()
