# Greaseweazle-EZ enclosure, revision 3

A redesign of revision 2, which could close crooked and pull its screws sideways. The case measures **115.7 × 54.5 × 16 mm**: 16 mm longer than revision 2, because the screws now sit outside the board.

[Assembled](assembled.png) · [Connectors](connectors.png) · [Exploded](exploded.png) · [Inside of the lid](lid-inside.png)

## What changed

| Revision 2 | Revision 3 |
|---|---|
| The lid could shift 0.6 mm; only the screws aligned it | Four spigots around the screws align the lid to within 0.2 mm |
| Screws passed through the board and cut into a deep, narrow post | Screws run beside the board, straight into M3 nuts |
| The board rested on a ledge that touched the solder of the USB connector | The board rests on four pegged supports, with 3 mm free underneath |
| The lid posts could rest on the board and tilt the lid | The lid rests on the base only, 0.15 mm clear of the board |
| The USB plug met a flat wall | A 1.2 mm recess takes the grip of the plug, up to 13.6 × 8.4 mm |

## Parts

- `bottom.stl`
- `top.stl`, for four **M3 nuts** (5.5 mm across, 2.4 mm high), or `top-selftap.stl`, where the screws cut their own thread
- four **M3 × 8 mm button-head screws**, as in revision 2

## Print and assemble

1. Print `fit-test.stl` first: the left end of both halves. The spigots should drop in without force, a nut should slide in, and two screws should pull the seam closed. If the spigots are tight, raise `spigot_gap` by 0.05; if a nut is tight, raise `nut_w` by 0.1.
2. Print both halves as supplied, exterior face on the bed, **without supports**, with a 0.20 mm first layer. The mouse ears need about 142 × 81 mm of bed. Snip them off afterwards.
3. Slide the nuts into the slots in the corners of the lid, from the middle of the end walls outwards.
4. Lower the board onto the pegs. It should lie flat and not rock. If it does rock, trim the solder tails.
5. Close the lid **by hand**. The seam must close without screws. If it does not, find the obstruction first.
6. Tighten the four screws in diagonal pairs until they are snug.

`assembled.blend` holds the case with the populated board, screws and nuts; the drawings in the manual are made from it.

The dimensions under *Fit* in `enclosure.scad` can be changed in the OpenSCAD Customizer. The design was checked against the board model and sliced in PrusaSlicer. It has not been printed yet.
