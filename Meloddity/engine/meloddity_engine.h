// Meloddity - stochastic melody and rhythm engine (no plug-in framework code in here)
// SPDX-License-Identifier: MIT
//
// How it works (after the way a Eurorack stochastic sequencer behaves, written from its manual; no code from it):
// a pattern is a loop of `length` 16th notes. Walking through it, each note gets a length (the Note value knob,
// varied by Variation), may become a rest (Rest) or tie into the next note (Legato), and gets a pitch: one of
// the notes between Low and High, picked with the chance its fader gives (the faders count from the key's root).
// The random numbers come from the dice: the same dice give the same pattern every loop, so moving a fader or
// knob changes what that roll plays. Realtime makes every loop roll fresh numbers. LFOs move the four rhythm
// knobs over time. Harmony adds a second note, a 3rd/4th/5th/6th/octave above in the key's scale.
#pragma once
#include <cstdint>
#include <vector>

namespace mel {

constexpr int kMinLen = 2, kMaxLen = 64;   // pattern length in 16ths
constexpr int kNumLfos = 4;

enum NoteValue : uint8_t { kV1 = 0, kV2, kV4, kV8, kV16, kV32, kNumValues };
enum Scale : uint8_t { kMajor = 0, kMinor, kDorian, kPhrygian, kLydian, kMixolydian, kLocrian, kHarmMinor, kMelMinor,
                       kPentMajor, kPentMinor, kNumScales };
enum Shape : uint8_t { kSine = 0, kTriangle, kRampUp, kRampDown, kSquare, kSampleHold, kSmoothRandom, kNumShapes };
enum SyncRate : uint8_t { kR16 = 0, kR8, kR4, kR2, kR1Bar, kR2Bars, kR4Bars, kR8Bars, kR16Bars, kNumSyncRates };
enum Harm : uint8_t { kH3rd = 0, kH4th, kH5th, kH6th, kHOct, kNumHarm };
// the LFO that moves each rhythm knob (LFO 1 -> Note value, ... LFO 4 -> Rest)
enum Target : uint8_t { kTNoteValue = 0, kTVariation, kTLegato, kTRest };

struct Lfo {
  uint8_t on = 0;
  uint8_t shape = kSine;
  uint8_t sync = 1;          // 1: rate in note lengths/bars (host tempo), 0: free, in Hz
  uint8_t syncRate = kR1Bar;
  float hz = 0.5f;           // 0.01-20
  int8_t amount = 30;        // -100..100 (% of the knob's range, either way)
  int16_t phase = 0;         // 0-359 degrees
};

struct Settings {
  // melody
  uint8_t prob[12] = { 80, 0, 40, 0, 60, 30, 0, 70, 0, 40, 0, 20 };  // % per semitone above the key's root
  uint8_t low = 48, high = 72;   // MIDI notes (60 = C3 in Logic and Live)
  uint8_t key = 0;               // 0 = C
  uint8_t scale = kMajor;        // for harmony
  // rhythm
  uint8_t noteValue = kV16;
  int8_t variation = 0;          // -100 (longer) .. 100 (shorter)
  uint8_t legato = 20;           // %
  uint8_t rest = 10;             // %
  uint8_t triplets = 0;          // Variation may pick triplet lengths
  uint8_t allow32 = 1;           // Variation may pick 1/32
  // velocity and harmony
  uint8_t velocity = 100;        // 1-127
  uint8_t velVar = 10;           // +/- 0-64
  uint8_t harmony = 0;           // %
  uint8_t harmMask = (1 << kH3rd) | (1 << kH5th);
  // pattern and output
  uint8_t length = 16;           // 2-64 16ths
  uint8_t channel = 1;           // 1-16
  // dice
  uint8_t melRealtime = 0, rhyRealtime = 0;
  uint32_t melSeed = 0x2545F491u, rhySeed = 0x9E3779B9u, lfoSeed = 0x85EBCA6Bu;
  Lfo lfo[kNumLfos];
};

// One note of a pass of the pattern. pitch < 0: a rest. Times in 16ths from the pass's start.
struct Step {
  double t = 0, dur = 0;
  int pitch = -1, harm = -1;     // before transposition
  uint8_t velocity = 0;
  bool legato = false;
};

// A note to play. ppq: quarter notes from song start.
struct NoteEvent { double ppq, length; uint8_t channel, note, velocity; bool harmony; };

const char* NoteValueName(int v);
const char* ScaleName(int s);
const char* ShapeName(int s);
const char* SyncRateName(int r);
const char* HarmName(int h);
double SyncRateQuarters(int r);
bool InScale(int scale, int semitone);   // is this many semitones above the root in the scale?

// LFO output, -1..1, at song position ppq (tempo turns free rates into song time).
double LfoValue(const Lfo& l, int index, uint32_t seed, double ppq, double tempo);
// The four rhythm knobs as the LFOs have moved them at ppq: note value (index, may be fractional),
// variation (-100..100), legato and rest (0-100).
void Modulated(const Settings& s, double ppq, double tempo, double out[4]);

// The steps of pass `pass` (the pattern's pass-th time round), in order.
void WalkPass(const Settings& s, int64_t pass, double tempo, std::vector<Step>& out);

// Every note whose note-on falls in [fromPpq, toPpq), its length taking in ties and legato. Pure: playback and
// Drag MIDI both use it. `transpose`: semitones added to every note.
void Collect(const Settings& s, double tempo, int transpose, double fromPpq, double toPpq, std::vector<NoteEvent>& out);

// What the pattern is doing at ppq, for the display.
struct Now { int pitch = -1, harm = -1; uint8_t velocity = 0; bool tied = false, rest = true; int step = 0; };
Now NowAt(const Settings& s, double tempo, int transpose, double ppq);

struct MidiOut { int offset; uint8_t status, data1, data2; };

// Real-time player. Follows the host transport and is silent while it is stopped.
class Player {
public:
  void Reset(double sampleRate);
  void Process(const Settings& s, bool playing, double ppqStart, double tempo, int transpose, int nFrames, std::vector<MidiOut>& out);
  void AllNotesOff(std::vector<MidiOut>& out, int offset);
  double Position() const { return mPos; }
  bool Running() const { return mWasPlaying; }
private:
  struct Sounding { double offPpq; uint8_t channel, note; };
  std::vector<Sounding> mSounding;
  std::vector<NoteEvent> mScratch;
  double mSampleRate = 44100.0, mExpected = -1.0, mPos = 0.0;
  bool mWasPlaying = false;
};

// Transposition from a played key: the shift (-5..+6) that moves the key's root to the played note's pitch class.
int TransposeFor(int key, int playedNote);

// A standard MIDI file of `bars` bars of the pattern from the start of the song.
std::vector<uint8_t> ExportMidi(const Settings& s, int bars, double tempo, int transpose);

} // namespace mel
