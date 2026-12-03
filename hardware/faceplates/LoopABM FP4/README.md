# LoopABM FP4 faceplate

Front panel for **LoopABM — looper for BulkyMidi**, adapted from tebl's
[BulkyMIDI-32 Dexed FP4](https://github.com/tebl/BulkyMIDI-32/tree/main/faceplates/BulkyMIDI-32%20Dexed%20FP4).

Open **LoopABM FP4.kicad_pro** in KiCad 9 or later, or open the PCB directly.
The local `mounting.pretty` library contains the original mounting footprint.
`LoopABM FP4-front.svg` shows the front artwork and mechanical cutouts.

![LoopABM FP4 front panel](LoopABM%20FP4-front.png)

## Controls

Labels follow the GPIO assignments in this repository's `config/loopa.ini`
and the actions in `baremetal/kernel.cpp`.

| Position | Panel label | GPIO | Action |
| --- | --- | --- | --- |
| Upper left | SELECT | 17 | Activate the current page; hold to return to Track/Home. On Clear Tape, hold confirms clearing. |
| Upper right | PLAY/STOP | 27 | Toggle transport; hold for all notes off. |
| Lower left | PREV | 22 | Previous page. |
| Lower right | NEXT | 23 | Next page. |

The encoder changes the selected value. POWER retains its original label.
All four button captions are on the front silkscreen. A bold KiCad stroke-font
**LoopABM** wordmark is centered in the lower panel strip.

## Mechanical and fabrication files

The original **100 × 35 mm** outline, **1.6 mm** board thickness, display window,
button/encoder/LED openings, and four mounting pads and drills are preserved.
This is a faceplate; it does not replace the electronics PCB.

`gerbers/` contains the copper, soldermask, front/back silkscreen, Edge.Cuts,
and Excellon drill outputs. Use the Gerber ZIP for ordering a two-layer,
1.6 mm FR4 panel. Board color and silkscreen color are fabrication choices.
Check the manufacturer's Gerber preview before ordering.

Validation: the 16 Edge.Cuts primitives, four mounting pads (including drill
sizes), and board thickness match the source exactly. Copper zones were refilled
before the final export. KiCad 9.0.7 DRC reports **zero errors and zero warnings**.
The original reference files were not modified.

## Attribution and license

Original mechanical design: **tebl**, BulkyMIDI-32 Dexed FP4 (rev. A),
[github.com/tebl/BulkyMIDI-32](https://github.com/tebl/BulkyMIDI-32).
The original back-side credit is retained, with the panel name updated.

Changes in this adaptation: LoopABM branding, current firmware button captions,
moving PREV/NEXT captions from the drawing layer to front silkscreen, and removing
an unused mirrored factory placeholder from the fabrication drawing layer.
The copied design and this adaptation are distributed under
**Creative Commons Attribution-ShareAlike 4.0 International**;
see [LICENSE-CC-BY-SA-4.0.txt](LICENSE-CC-BY-SA-4.0.txt).
