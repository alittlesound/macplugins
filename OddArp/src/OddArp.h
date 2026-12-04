// OddArp - probability arpeggiator (MIDI effect, iPlug2)
// SPDX-License-Identifier: MIT
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "oddarp_engine.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <random>
#include <string>
#include <vector>

const int kNumPresets = 1;

// Settings the host can automate; the rest is saved in the state chunk.
enum EParams
{
  kParamMode = 0,
  kParamRate,
  kParamOctaves,
  kParamGate,
  kParamHold,
  kParamSeedLock,
  kNumParams
};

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
  void OnIdle() override;

  // ---------------- editor (main thread) ----------------
  const oarp::Settings& Set() const { return mSettings; }
  void Edit(const std::function<void(oarp::Settings&)>& fn, bool undoable = true);
  void Undo();
  bool CanUndo() const { return !mUndo.empty(); }
  void Freeze() { mFrozen = mSettings; mHaveFrozen = true; }
  void Revert() { if (mHaveFrozen) Edit([&](oarp::Settings& s) { s = mFrozen; }); }
  bool HasFrozen() const { return mHaveFrozen; }
  void ToggleCapture();
  void NewRoll();

  enum Group { kGroupNote, kGroupJump, kGroupRatchet, kGroupGate };
  void RandomizeGroup(int group);             // a chance card's knobs
  void RandomizeLane(int lane);
  void ResetLanes();

  // the notes being arpeggiated (for the keyboard strip), and the last chord (for Drag MIDI)
  int HeldNotes(oarp::Held* out, int max) const;
  bool WriteMidiFile(const char* path);
  std::string TempMidiPath() const;
  int mExportBars = 4;
  int LaneStep() const { return mLaneStep.load(std::memory_order_relaxed); }
  double HostTempo() const { return mTempo.load(std::memory_order_relaxed); }

  void SetScale(float scale);
  float Scale() const { return mScale; }

  int mTab = 2;          // lanes tab: 0 Note chance, 1 Octave, 2 Ratchet, 3 Gate, 4 Velocity
  int mPage = 0;         // lane steps 1-16 or 17-32
  double mAmount = 0.4;  // dice amount
  float mScale = 0.75f;
  int mRev = 0;
  void Touch() { mRev++; }

private:
  void Publish();
  void SyncParams();
  void SetParamFromUI(int idx, double v);

  oarp::Settings mSettings, mFrozen;
  bool mHaveFrozen = false;
  std::vector<oarp::Settings> mUndo;
  std::mt19937 mRng;

  std::mutex mShareLock;
  oarp::Settings mShared;
  std::atomic<bool> mSharedDirty { true };

  oarp::Settings mAudio;
  oarp::Player mPlayer;
  std::vector<oarp::MidiOut> mOut;
  std::atomic<int> mLaneStep { -1 };
  std::atomic<double> mTempo { 120.0 };
  std::atomic<double> mPos { 0.0 };

  mutable std::mutex mHeldLock;        // the audio thread only try_locks it
  oarp::Held mHeld[oarp::kMaxHeld];
  int mNumHeld = 0;
  oarp::Held mLastChord[oarp::kMaxHeld];
  int mNumLastChord = 0;
};

using OddArpPlugin = PLUG_CLASS_NAME;
