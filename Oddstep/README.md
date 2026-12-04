# Oddstep

A probability step sequencer for Logic (MIDI FX, Audio Unit) and Ableton Live / Bitwig / Reaper
(VST3, CLAP). Eight tracks of up to 64 steps (four pages of 16), each on its own MIDI channel, so one
Oddstep can play eight instruments.

![Oddstep](docs/oddstep.png)

## What each step has

| Setting | What it does |
|---|---|
| Note chance | Chance the step plays at all |
| Velocity | |
| Pitch, variation chance, range | Melodic tracks: the note in the scale; the chance it moves, and how far (scale steps) |
| Gate length, variation chance, range | Note length as % of a step; the chance it changes, and by how much |
| Ratchet repeats, type, chance, variation chance | 1-4 hits in the step (even, speeding up, slowing down); the chance it ratchets; the chance the count changes |
| Tie | Hold into the next step |
| Nudge | Play up to half a step early or late |

## Tracks

Drum (always plays its note) or Melodic (pitch lane, scale). MIDI channel, note (or Learn from the
keyboard), own length (polymeter), clock division (1/32 to 1/4, triplets), direction (forward,
backward, pendulum, random), own swing, own scale. Mute. "Set all steps" sliders set one value on every step.

## Pattern

Length (1-64), swing, scale (any root; major, three minors, the seven modes, pentatonics, blues, whole
tone, chromatic, or Custom: pick the notes), applied at the next bar or instantly. Pages: copy a page,
paste it to another, or fill every page from this one, for one track or all.

## Dice

Every lane has a dice button (Alt-click: that lane on every track); Randomize track and Randomize all
tracks (in a track's settings); Randomize step.
"Dice amount" sets how far values move (10% nudges, 100% rerolls). Undo, Freeze and Revert are there
when a roll goes too far. **Seed**: off, the chances roll again every time round; on, every pass plays
the same rolls (and Drag MIDI exports exactly those). The dice button next to it rolls a new seed.

## Capture and Slip

**Capture** keeps looping the last 2-64 steps each track played, exactly as you heard them (notes,
pitch moves, ratchets); click it again to let go. **Slip** gives each captured step a chance, each time
round, to play fresh dice, so the loop slowly drifts. Lane **M** buttons switch a lane off (its neutral
value is used) without losing what you drew; Alt-click: that lane on every track.

## Drag MIDI

Drag the red button into the DAW for 1-32 bars of every track (each on its channel); drag a track's
name for just that track.

## Editing

- Click an empty step to add it (and select it); click a selected step to remove it; drag along a row
  to add or remove several. Right-click or Alt-click selects without changing.
- Click a track name for its settings; drag a track name into the DAW for its MIDI.
- Lanes: click or drag the bars; Alt-drag sets every step of the track.

A single-track version is in [OddstepOne](../OddstepOne/) (same code, `ODD_SINGLE`).

Building, testing and installing: [INSTALL-mac.txt](INSTALL-mac.txt), `build-mac.sh`, `tests/run_tests.sh`.
