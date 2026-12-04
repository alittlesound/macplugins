// OddArp - probability arpeggiator engine (no plug-in framework code in here)
// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <vector>

namespace oarp {

constexpr int kLaneSteps = 32;
constexpr int kMaxHeld = 32;

enum Mode : uint8_t { kUp = 0, kDown, kUpDown, kDownUp, kConverge, kDiverge, kAsPlayed, kRandom, kChord, kPinky, kNumModes };
enum OctaveOrder : uint8_t { kOctUp = 0, kOctDown, kOctBoth, kNumOctaveOrders };
enum Rate : uint8_t { k4 = 0, k4T, k8D, k8, k8T, k16D, k16, k16T, k32, kNumRates };
enum RatchetType : uint8_t { kEven = 0, kAccel, kDecel, kAny, kNumRatchetTypes };
// Where the chances come from: knobs times lanes, the knobs alone, or the lanes alone.
enum Source : uint8_t { kBoth = 0, kKnobs, kLanes, kNumSources };
enum Lane : uint8_t { kLNote = 0, kLOctave, kLJump, kLRatchet, kLRepeats, kLGate, kLGateChance, kLVelocity, kNumLanes };

// One step of the lanes (they loop over `laneSteps` steps of the arp, whatever notes are held).
struct LaneStep {
  uint8_t note = 100;        // % (with the knobs: times the Note knob)
  int8_t octave = 0;         // fixed octave shift, -2..+2
  uint8_t jump = 100;        // % (times the Octave jump knob)
  uint8_t ratchet = 100;     // % (times the Ratchet knob)
  uint8_t repMin = 2, repMax = 3;   // ratchet repeats, 2-8
  uint8_t gate = 60;         // % of a step, 5-100
  uint8_t gateChance = 100;  // % (times the Gate knob)
  uint8_t velocity = 100;    // % of the note's velocity
  uint8_t pad = 0;
};

struct Settings {
  // arp
  uint8_t mode = kUp;
  uint8_t rate = k16;
  uint8_t octaves = 1;       // 1-4
  uint8_t octaveOrder = kOctUp;
  uint8_t gate = 60;         // % of a step (when the gate lane isn't used)
  uint8_t swing = 50;        // 50-75
  uint8_t fixedVelocity = 0; // 0: as played, else this velocity
  uint8_t hold = 0;
  uint8_t channel = 0;       // 0: the channel the notes came in on, else 1-16
  uint8_t retrigger = 1;     // 1: a new chord starts the arp from its first note
  // chance knobs (each note rolls its own dice)
  uint8_t noteChance = 100;
  uint8_t velocityVar = 0;   // +/- velocity
  uint8_t jumpChance = 0;
  int8_t jumpMin = -1, jumpMax = 1;  // octaves, -3..+3
  uint8_t ratchetChance = 0;
  uint8_t repMin = 2, repMax = 3;    // 2-8
  uint8_t ratchetType = kEven;
  uint8_t gateChance = 0;
  uint8_t gateMin = 20, gateMax = 90;
  uint8_t source = kBoth;
  // lanes
  uint8_t laneSteps = 16;    // 1-32
  // bit per Lane. Lanes start muted where an untouched lane would change things on its own ("Lanes only"):
  // muted, they leave the knob alone with "Knobs + lanes". Drawing in a lane un-mutes it (the editor does that).
  uint16_t laneMute = (1 << kLJump) | (1 << kLRatchet) | (1 << kLRepeats) | (1 << kLGate) | (1 << kLGateChance);
  // dice
  uint8_t seedLocked = 0;
  uint8_t capture = 0;
  uint8_t captureLen = 8;    // arp steps, 2-32
  uint8_t slip = 0;
  uint32_t seed = 1;
  double captureAt = 0.0;    // song position (quarter notes) where Capture was pressed
  LaneStep lanes[kLaneSteps];
};

struct Held { uint8_t note, velocity, channel; uint32_t order; };   // order: when it was pressed

struct NoteEvent { double ppq; double length; uint8_t channel, note, velocity; bool jumped; };

double StepsPerQuarter(int rate);
const char* ModeName(int mode);
const char* RateName(int rate);

// The notes one arp cycle plays, in order, before any dice (octave span and mode applied), into `out`
// (room for kMaxSeq); returns how many. Chord mode: each entry is a chord of `chordSize` notes.
constexpr int kMaxSeq = kMaxHeld * 4 * 2;
int Sequence(const Settings& s, const Held* held, int n, int* out, int* chordSize);

// Every note whose note-on falls in [fromPpq, toPpq), for the held notes, when the arp started at tick
// `startTick` (ticks count from song start at the arp rate). Pure: playback and Drag MIDI use it.
void CollectArp(const Settings& s, const Held* held, int n, int64_t startTick, double fromPpq, double toPpq,
                std::vector<NoteEvent>& out);

struct MidiOut { int offset; uint8_t status, data1, data2; };

// Real-time player: notes in, arp out. Follows the host transport; runs on its own clock when stopped.
class Player {
public:
  void Reset(double sampleRate);
  void NoteOn(uint8_t channel, uint8_t note, uint8_t velocity, double atPpq);
  void NoteOff(uint8_t channel, uint8_t note);
  void Process(const Settings& s, bool playing, double ppqStart, double tempo, int nFrames, std::vector<MidiOut>& out);
  void AllNotesOff(std::vector<MidiOut>& out, int offset);
  int Held(oarp::Held* out, int max) const;     // the notes being arpeggiated (latched ones too)
  int LaneStep() const { return mLaneStep; }    // the lane step playing, -1 when silent
  double Position() const { return mPos; }

private:
  void Release();
  oarp::Held mKeys[kMaxHeld]; int mNumKeys = 0;        // keys down now
  oarp::Held mLatched[kMaxHeld]; int mNumLatched = 0;  // what Hold keeps
  uint32_t mOrder = 0;
  bool mHoldWasOn = false;
  int64_t mStartTick = 0;
  bool mNeedStart = true;
  struct Sounding { double offPpq; uint8_t channel, note; };
  std::vector<Sounding> mSounding;
  std::vector<NoteEvent> mScratch, mPending;   // mPending: ratchet hits due in a later block
  double mSampleRate = 44100.0, mExpected = -1.0, mFree = 0.0, mPos = 0.0;
  bool mWasPlaying = false;
  int mLaneStep = -1;
  bool mAllOff = false;
};

std::vector<uint8_t> ExportMidi(const Settings& s, const Held* held, int n, int bars, double tempo, double startPpq);

} // namespace oarp
