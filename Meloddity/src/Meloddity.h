// Meloddity - stochastic melody and rhythm generator (MIDI effect, iPlug2)
// SPDX-License-Identifier: MIT
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "meloddity_engine.h"
#include <atomic>
#include <random>
#include <string>
#include <vector>

const int kNumPresets = 1;

// Every setting on the panel is a parameter, so the host saves and automates it. The dice rolls (seeds), the
// Drag MIDI length and the window size are saved in the state chunk after them.
enum EParams
{
  kParamProb0 = 0,                     // 12 note faders, counted from the key's root
  kParamLow = kParamProb0 + 12,
  kParamHigh,
  kParamKey,
  kParamScale,
  kParamTranspose,
  kParamTransposeCh,
  kParamNoteValue,
  kParamVariation,
  kParamLegato,
  kParamRest,
  kParamTriplets,
  kParamAllow32,
  kParamMelRealtime,
  kParamRhyRealtime,
  kParamVelocity,
  kParamVelVar,
  kParamHarmony,
  kParamHarm0,                         // 3rd, 4th, 5th, 6th, octave
  kParamLength = kParamHarm0 + mel::kNumHarm,
  kParamChannel,
  kParamLfo0,                          // per LFO: on, shape, sync, synced rate, free rate, amount, phase
  kNumParams = kParamLfo0 + mel::kNumLfos * 7
};
enum ELfoParam { kLfoOn = 0, kLfoShape, kLfoSync, kLfoSyncRate, kLfoHz, kLfoAmount, kLfoPhase };
inline int LfoParam(int lfo, int which) { return kParamLfo0 + lfo * 7 + which; }

using namespace iplug;

class PLUG_CLASS_NAME final : public iplug::Plugin
{
public:
  PLUG_CLASS_NAME(const InstanceInfo& info);

#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
  void ProcessMidiMsg(const IMidiMsg& msg) override;
  void OnReset() override;
#endif
  bool SerializeState(IByteChunk& chunk) const override;
  int UnserializeState(const IByteChunk& chunk, int startPos) override;

  // ---------------- editor (main thread) ----------------
  mel::Settings Read() const;           // the settings as the parameters and dice have them now
  void SetFromUI(int idx, double v) { SetParamFromUI(idx, v); }   // a parameter changed by the panel (tells the host)
  void DiceMelody();
  void DiceRhythm();
  void DiceLfos();                      // new settings for all four LFOs (on/off stays)
  void DiceAll();
  bool WriteMidiFile(const char* path);
  std::string TempMidiPath() const;
  int mExportBars = 4;

  // what the audio thread is playing, for the display
  struct Shown { int pitch = -1, harm = -1, velocity = 0, step = 0; bool tied = false, rest = true, playing = false; };
  Shown NowShown() const;
  int Transposed() const { return mTranspose.load(std::memory_order_relaxed); }
  double ModKnob(int i) const { return mMod[i].load(std::memory_order_relaxed); }   // the rhythm knobs as the LFOs move them
  double LfoNow(int i) const { return mLfoNow[i].load(std::memory_order_relaxed); }
  double HostTempo() const { return mTempo.load(std::memory_order_relaxed); }
  int Rev() const { return mRev.load(std::memory_order_relaxed); }

  void SetScale(float scale);
  float Scale() const { return mScale; }
  float mScale = 0.75f;

private:
  void SetParamFromUI(int idx, double v);

  std::mt19937 mRng;
  std::atomic<uint32_t> mMelSeed, mRhySeed, mLfoSeed;
  std::atomic<int> mRev { 0 };          // goes up when the dice change (the display redraws)

  mel::Player mPlayer;
  std::vector<mel::MidiOut> mOut;
  std::atomic<int> mTranspose { 0 };
  std::atomic<double> mTempo { 120.0 };
  std::atomic<double> mMod[4];
  std::atomic<double> mLfoNow[mel::kNumLfos];
  std::atomic<int> mNowPitch { -1 }, mNowHarm { -1 }, mNowVel { 0 }, mNowStep { 0 };
  std::atomic<bool> mNowTied { false }, mNowRest { true }, mPlaying { false };
};

using MeloddityPlugin = PLUG_CLASS_NAME;
