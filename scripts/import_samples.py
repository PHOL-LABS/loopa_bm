#!/usr/bin/env python3
"""Re-create the bundled CC0 melodic bank from pinned upstream WAVs.

Requires ffmpeg; packaging and normal CI use the checked-in prepared WAVs.
"""
import argparse
from array import array
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import math
from pathlib import Path
import re
import statistics
import subprocess
import sys
import time
import urllib.parse
import urllib.request
import wave

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".cache/sample-sources"
RATE = 48000


def blob_hash(data):
    return hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()


def download(url, destination, expected_blob=None):
    if destination.is_file():
        data = destination.read_bytes()
        if not expected_blob or blob_hash(data) == expected_blob:
            return data
    for attempt in range(3):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": "Loopa-Synth-sample-importer"})
            with urllib.request.urlopen(request, timeout=90) as response:
                data = response.read()
            if expected_blob and blob_hash(data) != expected_blob:
                raise ValueError(f"Upstream blob mismatch: {url}")
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(data)
            return data
        except Exception:
            if attempt == 2:
                raise
            time.sleep(attempt + 1)


def raw_url(library, path, revision=None):
    return (f"https://raw.githubusercontent.com/{library['repository']}/"
            f"{revision or library['revision']}/{urllib.parse.quote(path, safe='/')}")


def decode(path, rate, channels, filters=None):
    command = ["ffmpeg", "-v", "error", "-i", str(path)]
    if filters:
        command += ["-af", filters]
    command += ["-ar", str(rate), "-ac", str(channels), "-f", "s16le", "-"]
    pcm = array("h", subprocess.check_output(command))
    if sys.byteorder != "little":
        pcm.byteswap()
    return pcm


def estimate_pitch(path):
    """Short YIN-style difference analysis, used to disambiguate octave labels."""
    pcm = decode(path, 8000, 1)
    peak_index = max(range(len(pcm)), key=lambda i: abs(pcm[i]))
    estimates = []
    for offset in (320, 800, 1600):
        start = min(peak_index + offset, max(0, len(pcm) - 641))
        values = [v / 32768.0 for v in pcm[start:start + 641]]
        if len(values) < 641 or max(map(abs, values)) < 0.0005:
            continue
        scores = [1.0, 1.0]
        total = 0.0
        for lag in range(1, 129):
            difference = sum((values[i] - values[i + lag]) ** 2 for i in range(512))
            total += difference
            score = difference * lag / total if total else 1.0
            if lag > 1:
                scores.append(score)
        candidates = [lag for lag in range(3, 128)
                      if scores[lag] < 0.18 and scores[lag] <= scores[lag-1]
                      and scores[lag] < scores[lag+1]]
        lag = candidates[0] if candidates else min(range(3, 128), key=scores.__getitem__)
        if scores[lag] > 0.45:
            continue
        left, center, right = scores[lag-1:lag+2]
        denominator = left - 2 * center + right
        refined = lag + (0.5 * (left - right) / denominator if denominator else 0)
        estimates.append(69 + 12 * math.log2(8000 / refined / 440))
    if not estimates:
        raise ValueError(f"Cannot establish a melodic pitch: {path}")
    return statistics.median(estimates)


def source_note(item, library, path):
    measured = estimate_pitch(path)
    if "mapping_file" in item:
        url = raw_url(library, item["mapping_file"], library["mapping_revision"])
        mapping = download(url, CACHE / library["mapping_revision"] /
                           (item["mapping_file"] + ".txt")).decode("utf-8-sig")
        basename = Path(item["path"]).name
        notes = set()
        for region in re.findall(r"<region>(.*?)(?=<|$)", mapping, re.S):
            sample = re.search(r"sample=([^\r\n]+)", region)
            key = re.search(r"pitch_keycenter=(\d+)", region)
            if sample and key and sample.group(1).strip().replace("\\", "/").split("/")[-1] == basename:
                notes.add(int(key.group(1)))
        if len(notes) != 1:
            raise ValueError(f"No unique SFZ root mapping: {item['path']}")
        note = notes.pop()
        # A dominant overtone may be one octave above the fundamental.
        if min(abs(measured - note), abs(measured - note - 12)) > 0.7:
            raise ValueError(f"SFZ/pitch disagreement for {item['name']}: {note}, {measured:.2f}")
    else:
        match = re.search(r"_([A-G])([#b]?)(-?\d)(?:_|\.)", Path(item["path"]).name)
        if not match:
            raise ValueError(f"Missing source note: {item['path']}")
        letter, accidental, octave = match.groups()
        note = (int(octave) + 1) * 12 + {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}[letter]
        note += {"": 0, "#": 1, "b": -1}[accidental]
        # Recordists differ on middle-C octave naming. Preserve pitch class and
        # use the audio to select the octave, never just the filename's octave.
        choices = [note - 12, note, note + 12]
        note = min(choices, key=lambda value: abs(value - measured))
        if abs(note - measured) > 0.7:
            raise ValueError(f"Filename/pitch disagreement for {item['name']}: {note}, {measured:.2f}")
    return note, round(measured, 3)


def prepare(item, library):
    source = CACHE / (item["blob_sha1"] + ".wav")
    data = download(raw_url(library, item["path"]), source, item["blob_sha1"])
    note, measured = source_note(item, library, source)
    with wave.open(str(source), "rb") as wav:
        source_rate = wav.getframerate()
    pitched_rate = round(source_rate * 2 ** ((60 - note) / 12))
    pcm = decode(source, RATE, 2, f"asetrate={pitched_rate},aresample={RATE}:filter_size=64")
    peak = max(map(abs, pcm))
    threshold = max(8, peak * 0.001)
    first = next(i // 2 for i, value in enumerate(pcm) if abs(value) >= threshold)
    last = len(pcm) // 2 - next(i // 2 for i, value in enumerate(reversed(pcm)) if abs(value) >= threshold)
    first = max(0, first - int(RATE * 0.003))
    last = min(len(pcm) // 2, last + int(RATE * 0.1), first + int(RATE * 7.9))
    pcm = pcm[first * 2:last * 2]
    frames = len(pcm) // 2
    gain = (32767 * 10 ** (-3 / 20)) / max(map(abs, pcm))
    fade_in, fade_out = 96, min(1440, frames // 4)
    for frame in range(frames):
        envelope = min(1.0, frame / fade_in, (frames - 1 - frame) / fade_out)
        for channel in range(2):
            index = frame * 2 + channel
            pcm[index] = round(pcm[index] * gain * envelope)
    output = ROOT / "samples" / f"{item['number']:03}.wav"
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(str(output), "wb") as wav:
        wav.setparams((2, 2, RATE, frames, "NONE", "not compressed"))
        wav.writeframes(pcm.tobytes())
    result = dict(item, file=f"samples/{output.name}", root_note=60,
                  source_note=note, measured_source_midi=measured,
                  source_sha256=hashlib.sha256(data).hexdigest(),
                  sha256=hashlib.sha256(output.read_bytes()).hexdigest(),
                  frames=frames, sample_rate=RATE, seconds=round(frames/RATE, 3),
                  license="CC0-1.0", source_url=raw_url(library, item["path"]))
    print(f"{item['number']:03}: {item['name']}: source MIDI {note} ({measured:.2f}), {frames/RATE:.2f}s", flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=4)
    args = parser.parse_args()
    sources = json.loads((ROOT / "samples/sources.json").read_text())
    for key, library in sources["libraries"].items():
        data = download(raw_url(library, "LICENSE"), CACHE / f"{key}-LICENSE.txt", library["license_blob"])
        destination = ROOT / "samples/licenses" / f"{key}-CC0.txt"
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(data)
    with ThreadPoolExecutor(max_workers=max(1, min(8, args.jobs))) as pool:
        futures = [(item, pool.submit(prepare, item, sources["libraries"][item["library"]]))
                   for item in sources["samples"]]
        results, errors = [], []
        for item, future in futures:
            try:
                results.append(future.result())
            except Exception as error:
                errors.append(f"{item['number']:03} {item['name']}: {error}")
        if errors:
            raise ValueError("Sample preparation failed:\n" + "\n".join(errors))
    original = [
        ("Bowed bass", "Bowed Bass/BowedBass_60.wav"),
        ("Kick", "DnB Kit/Kick_65.wav"),
        ("Snare", "DnB Kit/Snare_66.wav"),
        ("Closed hi-hat", "DnB Kit/ClosedHH_67.wav"),
    ]
    legacy = []
    for number, (name, path) in enumerate(original, 1):
        file = "legacy/res/samples/" + path
        legacy.append(dict(number=number, name=name, file=file, root_note=60,
                           sha256=hashlib.sha256((ROOT / file).read_bytes()).hexdigest(),
                           license="Original Loopa resource (unchanged)"))
    catalog = dict(version=1, libraries=sources["libraries"], processing={
        "format": "PCM16 stereo, 48000 Hz", "root_note": 60,
        "maximum_seconds": 7.9, "peak_dbfs": -3,
        "edits": "Retune by resampling; trim silence with 3ms/100ms guards; 2ms attack and 30ms tail fades.",
        "ffmpeg": subprocess.check_output(["ffmpeg", "-version"], text=True).splitlines()[0],
    }, samples=legacy + results)
    (ROOT / "samples/catalog.json").write_text(json.dumps(catalog, indent=2) + "\n")
    print(f"Prepared {len(results)} melodic additions; {len(legacy + results)} total samples.")


if __name__ == "__main__":
    main()
