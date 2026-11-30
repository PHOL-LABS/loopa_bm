# Loopa melodic sample bank

The bank has 32 numbered sounds: the four original Loopa resources plus
28 prepared melodic recordings in `005.wav` through `032.wav`.

All additions are stereo PCM16 at 48 kHz, tuned around **MIDI note 60**
(middle C), peak-normalized to -3 dBFS and capped at 7.9 seconds. Leading
silence is trimmed with a short guard, and attack/tail fades avoid hard cuts.
The upstream recordings use different octave conventions; roots were checked
against SFZ mappings where available and measured from the audio before
pitch conversion. These are single sampled notes, playable across the MIDI
keyboard through Loopa's transposition; they are not multisampled instruments.

On the SH1106: choose a track, open **Sample**, turn the encoder to its number,
then press **Select**. Play MIDI notes or use the **Audition** page.

| Number | Sound | Source |
| --- | --- | --- |
| 001 | Bowed bass | Original Loopa |
| 002 | Kick | Original Loopa |
| 003 | Snare | Original Loopa |
| 004 | Closed hi-hat | Original Loopa |
| 005 | Grand piano | VCSL |
| 006 | Upright piano | VCSL |
| 007 | FM electric piano | VCSL |
| 008 | Bowed psaltery | VCSL |
| 009 | Harpsichord | VCSL |
| 010 | Folk harp | VCSL |
| 011 | Plucked psaltery | VCSL |
| 012 | Kalimba | VCSL |
| 013 | Marimba | VCSL |
| 014 | Vibraphone | VCSL |
| 015 | Glockenspiel | VCSL |
| 016 | Xylophone | VCSL |
| 017 | Strumstick | VCSL |
| 018 | Pipe organ | VCSL |
| 019 | Renaissance organ | VCSL |
| 020 | Alto recorder | VCSL |
| 021 | Ocarina | VCSL |
| 022 | Harmonica | VCSL |
| 023 | Tenor saxophone | VCSL |
| 024 | Flute | VSCO 2 CE |
| 025 | Oboe | VSCO 2 CE |
| 026 | Clarinet | VSCO 2 CE |
| 027 | Bassoon | VSCO 2 CE |
| 028 | Trumpet | VSCO 2 CE |
| 029 | French horn | VSCO 2 CE |
| 030 | Violin | VSCO 2 CE |
| 031 | Cello | VSCO 2 CE |
| 032 | Viola ensemble | VSCO 2 CE |

## Sources and licensing

All **28 additions** are CC0 1.0 recordings from:

- [Versilian Community Sample Library](https://github.com/sgossner/VCSL),
  Versilian Studios LLC and contributors.
- [VSCO 2 Community Edition](https://github.com/sgossner/VSCO-2-CE),
  recorded by Sam Gossner and Simon Dalzell; sample editing by Elan Hickler / Soundemote.

Full license texts are included in `licenses/`. The four original resources
are preserved separately in `legacy/res/samples/`; the CC0 notice above
applies to the additions. `sources.json` pins exact upstream commits and
Git blob hashes. `catalog.json` records each input/output checksum, source
root, duration, processing and download URL.

## Re-create and validate

The prepared WAVs are stored in the repository, so normal builds do not
download or convert samples. To re-create them, install ffmpeg and run:

```sh
python3 scripts/import_samples.py
python3 scripts/sample_bank.py
bash scripts/test.sh
```

The importer fetches only the selected files, verifies upstream Git blob
hashes and caches original recordings in `.cache/sample-sources/`. FFmpeg
is needed only when re-creating the prepared assets. The host suite loads
and plays all 32 files through the actual firmware sampler at MIDI notes
60 and 72, with address and undefined-behavior sanitizers.

For an existing SD card, create/extract the sample-only overlay at its root:

```sh
python3 scripts/sample_bank.py --addon dist/melodic-samples.zip
```

The overlay supplies `samples/005.wav`–`032.wav`, credits, licenses and
`SAMPLES.txt`. The complete SD-card packager automatically includes all 32
sounds, the same index and credits.
