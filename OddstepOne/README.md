# Oddstep One

The single-track version of [Oddstep](../Oddstep/): one track of up to 64 steps, all four rows of 16 on
screen at once, with the same chance, ratchet, gate, pitch, nudge, scale, dice and Drag MIDI features.
A MIDI effect for Logic (AU MIDI FX) and Live / Bitwig / Reaper (VST3, CLAP).

![Oddstep One](docs/oddstepone.png)

- Click a row's label (Steps 1–16 ...) to pick the 16 steps the lanes below show.
- The bar above the rows sums up the track; click it for the track settings (drum or melodic, MIDI
  channel, note and Learn, clock division, direction, swing, scale, Set all steps) and Randomize track.
- Copy row / Paste to… / Fill all rows copy whole rows of 16 steps.

Everything else works as in Oddstep: see [its README](../Oddstep/README.md).

The code is Oddstep's (`../Oddstep/engine`, `../Oddstep/src`) built with `ODD_SINGLE 1` (config.h), so
fixes reach both. Building, testing and installing: [INSTALL-mac.txt](INSTALL-mac.txt), `build-mac.sh`,
`../Oddstep/tests/run_tests.sh`.
