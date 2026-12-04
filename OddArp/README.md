# OddArp

A probability arpeggiator for Logic (AU MIDI FX) and Live / Bitwig / Reaper (VST3, CLAP), from the
same family as [Oddstep](../Oddstep/).

![OddArp](docs/oddarp.png)

## Arp

Modes: Up, Down, Up/Down, Down/Up, Converge, Diverge, As played, Random, Chord, Pinky up. Rate 1/4
to 1/32 with triplets and dotted values, octaves 1-4 (up, down, or up & down), gate, swing, velocity
as played or fixed, Hold, MIDI channel, Retrigger (a new chord starts from the first note, or the arp
keeps its place in the bar).

## Chance (every note rolls its own dice)

| Card | Settings |
|---|---|
| Note | chance a note plays; velocity variation |
| Octave jump | chance a note jumps; jump range (e.g. -1 to +2 octaves) |
| Ratchet | chance a note ratchets; repeats range (a new count each time, e.g. 2-5); type: even, accel, decel, any |
| Gate | chance the gate changes; gate range |

Each card's dice rolls its settings; **Dice amount** sets how far.

## Lanes

1-32 steps that loop on their own, whatever you hold: note chance, a fixed octave shift, jump
chance, ratchet chance, a repeats range per step, gate length and chance, velocity. **Chance from**:

- **Knobs + lanes**: each step's bar scales its knob (lanes at 100% or muted: the knobs alone; a knob at
  100%: the bars are the chances).
- **Knobs only**: lanes ignored.
- **Lanes only**: each bar is the chance itself. Muted note chance: every note plays; other muted lanes: off.

Every lane has a mute (M) and a dice. Lanes that would change notes on their own start muted; drawing
in a lane turns it on. Alt-drag sets every step.

## Seed, Capture, Slip

Seed lock repeats the same rolls; the dice next to it rolls a new seed. **Capture** keeps looping the
last 2-32 notes you heard, octave jumps and ratchets included; **Slip** lets some of them roll afresh
each time round, so the loop drifts. Undo, Freeze, Revert.

## Drag MIDI

Drag the red button into the DAW for 1-16 bars of the arp of the last notes you played.

Building, testing and installing: [INSTALL-mac.txt](INSTALL-mac.txt), `build-mac.sh`, `tests/run_tests.sh`.
