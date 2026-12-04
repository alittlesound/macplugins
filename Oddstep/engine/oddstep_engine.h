// Oddstep - probability step sequencer engine (no plug-in framework code in here)
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <vector>

namespace odd {

constexpr int kTracks = 8;
constexpr int kSteps = 64;          // 4 pages of 16
constexpr int kStepsPerPage = 16;
constexpr int kNumScales = 15;      // last one is Custom

enum Direction : uint8_t { kForward = 0, kBackward, kPendulum, kRandom, kNumDirections };
enum RatchetType : uint8_t { kEven = 0, kAccel, kDecel, kNumRatchetTypes };
enum Division : uint8_t { kDiv32 = 0, kDiv16T, kDiv16, kDiv8T, kDiv8, kDiv4, kNumDivisions };
// The lanes (step settings shown as bars). A muted lane is ignored: its neutral value is used instead.
enum Lane : uint8_t { kLaneNote = 0, kLaneVelocity, kLanePitch, kLanePitchVar, kLanePitchRange, kLaneGate, kLaneGateVar,
                      kLaneGateRange, kLaneRatchet, kLaneRatchetChance, kLaneRatchetVar, kNumLanes };

struct Step {
  uint8_t on = 0;
  uint8_t chance = 100;      // note chance, %
  uint8_t velocity = 100;    // 1-127
  int8_t pitch = 0;          // scale degrees above the track's root (melodic tracks)
  uint8_t pitchVarChance = 0;
  uint8_t pitchRange = 2;    // scale degrees, 1-7
  uint8_t gate = 50;         // % of a step, 5-100
  uint8_t gateVarChance = 0;
  uint8_t gateRange = 20;    // %, 0-50
  uint8_t ratchet = 1;       // hits per step, 1-4
  uint8_t ratchetChance = 100;
  uint8_t ratchetVarChance = 0;
  uint8_t ratchetType = kEven;
  uint8_t tie = 0;           // hold into the next step
  int8_t nudge = 0;          // % of a step, -50 (early) to +50 (late)
  uint8_t pad = 0;
};

struct Track {
  uint8_t drum = 1;          // 1: always plays baseNote; 0: melodic, uses pitch + scale
  uint8_t channel = 1;       // 1-16
  uint8_t baseNote = 36;
  uint8_t length = 0;        // 0 = pattern length, else 1-64
  uint8_t division = kDiv16;
  uint8_t direction = kForward;
  int8_t swing = -1;         // -1 = pattern swing, else 50-75
  int8_t scale = -1;         // -1 = pattern scale, else scale index (root and custom notes stay the pattern's)
  uint8_t mute = 0;
  uint8_t pad = 0;
  uint16_t laneMute = 0;     // bit per Lane
  Step steps[kSteps];
};

struct Pattern {
  uint8_t length = 16;       // 1-64
  uint8_t swing = 50;        // 50-75 %
  uint8_t root = 0;          // 0 = C
  uint8_t scale = 1;         // natural minor
  uint16_t customMask = 0x5AD; // C natural minor
  uint8_t scaleAtNextBar = 1;
  uint8_t seedLocked = 0;
  uint32_t seed = 1;
  Track tracks[kTracks];
  // Capture: loop the last `captureLen` steps each track played before `captureAt` (song position in
  // quarter notes), as they were played. Slip: the chance, each pass, that a captured step rolls afresh.
  uint8_t capture = 0;
  uint8_t captureLen = 8;    // steps, 2-64
  uint8_t slip = 0;          // %, 0-100
  uint8_t pad2 = 0;
  double captureAt = 0.0;
};

// The count whose step and dice a track's `count`-th tick replays (Capture), or `count` itself.
int64_t CapturedCount(const Pattern& p, int track, int64_t count);

const char* ScaleName(int scale);
// semitone mask (bit n = n semitones above the root) of a scale; Custom uses `customMask`
uint16_t ScaleMask(int scale, uint16_t customMask);
// MIDI note of `degree` scale degrees above the root in the octave at or below `baseNote`
int DegreeToNote(int baseNote, int root, uint16_t mask, int degree);
double StepsPerQuarter(int division);

// A note the sequencer plays, in quarter notes (ppq) from song start.
struct NoteEvent {
  double ppq;        // note-on time
  double length;     // in quarter notes
  uint8_t channel;   // 1-16
  uint8_t note;
  uint8_t velocity;
  uint8_t track;
};

struct ScaleState { uint8_t root; uint8_t scale; uint16_t customMask; };

// Every note whose note-on falls in [fromPpq, toPpq). Pure function of the pattern and the seed:
// playback, looping and MIDI export all use it, so the same song position always gives the same
// notes (an unlocked seed rolls new dice on every pass because the position keeps growing; a locked
// one repeats each track's cycle). `scale` overrides the pattern's scale (nullptr: use the pattern's),
// which is how a scale change waits for the next bar.
void CollectNotes(const Pattern& p, double fromPpq, double toPpq, std::vector<NoteEvent>& out,
                  const ScaleState* scale = nullptr);

// The step a track plays on its `count`-th clock tick (counting from song start), or -1 if none.
int StepForCount(const Pattern& p, int track, int64_t count);

// One MIDI message for the host, with a sample offset inside the block.
struct MidiOut { int offset; uint8_t status, data1, data2; };

// Real-time player: follows the host transport and turns CollectNotes into note-ons and note-offs.
class Player {
public:
  void Reset(double sampleRate);
  // transport for this block; `pattern` is the audio thread's own copy
  void Process(const Pattern& pattern, bool playing, double ppqStart, double tempo, int nFrames,
               std::vector<MidiOut>& out);
  void AllNotesOff(std::vector<MidiOut>& out, int offset);
  // last step each track played (for the playhead), -1 when stopped
  int PlayingStep(int track) const { return mPlayhead[track]; }

private:
  struct Held { double offPpq; uint8_t channel, note; };
  std::vector<Held> mHeld;
  std::vector<NoteEvent> mScratch, mPending;   // mPending: ratchet hits due in a later block
  double mSampleRate = 44100.0;
  double mExpectedPpq = -1.0;
  bool mWasPlaying = false;
  bool mHaveScale = false;
  ScaleState mScale = { 0, 1, 0x5AD };
  int mPlayhead[kTracks] = { -1, -1, -1, -1, -1, -1, -1, -1 };
};

// Standard MIDI File (format 0, 96 ppq) of `bars` 4/4 bars from song start. track < 0: all tracks
// (each on its own channel), else just that track.
// startPpq: where in the song to start (the Capture point when a loop is captured, so the file holds it).
std::vector<uint8_t> ExportMidi(const Pattern& p, int bars, int track, double tempo, double startPpq = 0.0);

void InitPattern(Pattern& p);   // the default pattern a new instance starts with

} // namespace odd
