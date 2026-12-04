// Oddstep - probability step sequencer (MIDI effect, iPlug2)
// SPDX-License-Identifier: MIT
#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "oddstep_engine.h"
#include <atomic>
#include <functional>
#include <mutex>
#include <random>
#include <string>
#include <vector>

const int kNumPresets = 1;

// Oddstep One (OddstepOne/) is this same code built with ODD_SINGLE=1: one track, its 64 steps in four rows.
#ifndef ODD_SINGLE
#define ODD_SINGLE 0
#endif
constexpr int kUiTracks = ODD_SINGLE ? 1 : odd::kTracks;   // tracks shown and saved as host parameters

// Settings the host can automate. The steps and track settings are saved in the state chunk.
enum EParams
{
  kParamLength = 0,
  kParamSwing,
  kParamSeedLock,
  kParamMuteFirst,
  kNumParams = kParamMuteFirst + kUiTracks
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
  void OnParamChange(int paramIdx) override;
  bool SerializeState(IByteChunk& chunk) const override;
  int UnserializeState(const IByteChunk& chunk, int startPos) override;
  void OnIdle() override;

  // ---------------- used by the editor (main thread) ----------------
  const odd::Pattern& Pat() const { return mPattern; }
  // Change the pattern; the audio thread picks the change up at its next block.
  // undoable: the state before the change can be brought back with Undo().
  void Edit(const std::function<void(odd::Pattern&)>& fn, bool undoable = true);
  void Undo();
  bool CanUndo() const { return !mUndo.empty(); }
  void Freeze() { mFrozen = mPattern; mHaveFrozen = true; }
  void Revert();
  bool HasFrozen() const { return mHaveFrozen; }

  // The dice. `amount` 0-1: how far values move from where they are (1 = anywhere).
  enum Lane { kLaneNote, kLaneVelocity, kLanePitch, kLanePitchVar, kLanePitchRange, kLaneGate, kLaneGateVar,
              kLaneGateRange, kLaneRatchet, kLaneRatchetChance, kLaneRatchetVar, kNumLanes };
  void RandomizeLane(int track, int lane);       // track < 0: every track
  void RandomizeTrack(int track);
  void RandomizeAllTracks();
  void RandomizeStep(int track, int step);
  void ClearTrack(int track);
  void NewRoll();                                // a new seed
  // Capture: loop the last CaptureLen steps heard (from now); again: let go
  void ToggleCapture();
  double SongPosition() const { return mPpqNow.load(std::memory_order_relaxed); }

  // Pages: copy one 16-step page to others, for one track (track >= 0) or all.
  void CopyPage(int page) { mClipPage = page; mHaveClip = true; mClip = mPattern; }
  bool HasPageClip() const { return mHaveClip; }
  void PastePage(int toPage, int track);
  void FillAllPages(int fromPage, int track);

  bool WriteMidiFile(const char* path, int track);
  std::string TempMidiPath(int track) const;
  int mExportBars = 8;

  // Learn a track's note from the next note played into the plug-in.
  void LearnNote(int track) { mLearnTrack.store(track); }
  int Learning() const { return mLearnTrack.load(); }

  int PlayingStep(int track) const { return mPlayhead[track].load(std::memory_order_relaxed); }
  bool Playing() const { return mPlaying.load(std::memory_order_relaxed); }
  double HostTempo() const { return mTempo.load(std::memory_order_relaxed); }

  void SetScale(float scale);
  float Scale() const { return mScale; }

  // editor selection (saved with the project so the window comes back as it was)
  int mTrack = 4;
  int mStep = 0;
  int mPage = 0;
  int mTab = 1;            // 0 Note, 1 Pitch, 2 Gate length, 3 Ratchet
  bool mTrackView = false; // inspector shows the track instead of the step
  bool mAllTracks = false; // page copy scope
  double mAmount = 0.4;    // dice amount
  float mScale = 0.75f;
  bool mScalePicker = false;

  std::function<void()> mOnChanged;   // the editor's redraw hook
  int mRev = 0;                       // goes up whenever the pattern or the editor's selection changes
  void Touch() { mRev++; }

private:
  void Publish();
  void SyncParamsFromPattern();
  void SetParamFromUI(int idx, double value);

  odd::Pattern mPattern;              // main thread's copy, what the editor shows
  odd::Pattern mFrozen;
  bool mHaveFrozen = false;
  odd::Pattern mClip;
  int mClipPage = 0;
  bool mHaveClip = false;
  std::vector<odd::Pattern> mUndo;
  std::mt19937 mRng;

  std::mutex mShareLock;              // guards mShared
  odd::Pattern mShared;
  std::atomic<bool> mSharedDirty { true };

  odd::Pattern mAudio;                // audio thread's copy
  odd::Player mPlayer;
  std::vector<odd::MidiOut> mOut;
  std::atomic<int> mPlayhead[odd::kTracks];
  std::atomic<bool> mPlaying { false };
  std::atomic<double> mTempo { 120.0 };
  std::atomic<double> mPpqNow { 0.0 };
  std::atomic<int> mLearnTrack { -1 };
  std::atomic<int> mLearnedNote { -1 };
};

using Oddstep = PLUG_CLASS_NAME;
