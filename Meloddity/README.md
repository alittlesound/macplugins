# Meloddity

A MIDI effect that writes melodies with dice (VST3, Audio Unit MIDI FX, CLAP; macOS).

![Meloddity](docs/meloddity.png)

- **Melody:** twelve faders, one per note counted from the key's root, set the chance each note is picked;
  **Low** and **High** set the range. **Dice melody** rolls new notes for the same faders.
- **Rhythm:** **Note value** (1/1 to 1/32), **Variation** (left: longer notes, right: shorter, middle: off;
  optionally triplets and 1/32), **Legato** (the chance a note ties into the next) and **Rest** (the chance a note
  is dropped). **Dice rhythm** rolls new lengths, rests and ties.
- The same dice play the same pattern every loop, so moving a fader or knob changes what that roll plays.
  **Realtime** rolls new dice every loop.
- **Pattern length:** 2 to 64 sixteenths: type it, or drag on it.
- **Key:** the global key (the faders start at its root) and a scale for harmony. **Transpose from keys:**
  the key you play becomes the root.
- **Velocity variation** around a base velocity, and **Harmony**: the chance of a second note a 3rd, 4th, 5th,
  6th or octave above, in the key's scale.
- **Four LFOs**, one on each rhythm knob: seven shapes, synced to the host tempo or free in Hz, amount and phase.
  **Dice LFOs** gives all four new settings.
- **Drag MIDI:** a MIDI clip (1-16 bars) of what Meloddity plays from the start of the song.
- Window sizes 75 / 100 / 150 / 200 %.

Every setting is a parameter, so the DAW saves and automates it; the dice are saved with the project too.

Install: see [INSTALL-mac.txt](INSTALL-mac.txt). Build it yourself: `./build-mac.sh`.
Engine tests: `tests/run_tests.sh`.
