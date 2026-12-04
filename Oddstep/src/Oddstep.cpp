// Oddstep - probability step sequencer (MIDI effect, iPlug2)
// SPDX-License-Identifier: MIT
#include "Oddstep.h"
#include "IPlug_include_in_plug_src.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#include "ui/Theme.h"
#endif

static_assert((int)Oddstep::kLaneNote == (int)odd::kLaneNote && (int)Oddstep::kLaneRatchetVar == (int)odd::kLaneRatchetVar &&
              (int)Oddstep::kNumLanes == (int)odd::kNumLanes, "plug-in and engine lanes must match");

namespace {
constexpr int kStateVersion = 2;
constexpr int kMaxUndo = 64;
}

PLUG_CLASS_NAME::PLUG_CLASS_NAME(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  GetParam(kParamLength)->InitInt("Pattern Length", 16, 1, odd::kSteps, "steps");
  GetParam(kParamSwing)->InitInt("Swing", 50, 50, 75, "%");
  GetParam(kParamSeedLock)->InitBool("Seed Lock", false, "", 0, "", "Off", "On");
  for (int t = 0; t < kUiTracks; t++) {
    char name[24];
    if (ODD_SINGLE) std::snprintf(name, sizeof name, "Mute");
    else std::snprintf(name, sizeof name, "Mute %c", 'A' + t);
    GetParam(kParamMuteFirst + t)->InitBool(name, false, "", 0, "", "Off", "On");
  }
  for (auto& p : mPlayhead) p.store(-1);

  odd::InitPattern(mPattern);
#if ODD_SINGLE
  // one melodic track on channel 1, from C3; the engine's other tracks stay silent
  mPattern.tracks[0].drum = 0;
  mPattern.tracks[0].baseNote = 60;
  mTrack = 0;
#endif
  mPattern.seed = (uint32_t)mRng() | 1u;
  mShared = mPattern;
  mAudio = mPattern;

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, mScale); };
  mLayoutFunc = [&](iplug::igraphics::IGraphics* g) {
    if (g->NControls()) return;
    oddplug::ui::BuildUI(g, *this);
  };
#endif
}

// ---------------------------------------------------------------- audio thread

#if IPLUG_DSP
void Oddstep::OnReset()
{
  mPlayer.Reset(GetSampleRate());
  mOut.reserve(2048);
}

void Oddstep::ProcessMidiMsg(const IMidiMsg& msg)
{
  // what is played into the plug-in passes through, so the instrument after it can still be played
  SendMidiMsg(msg);
  if (msg.StatusMsg() == IMidiMsg::kNoteOn && msg.Velocity() > 0 && mLearnTrack.load() >= 0)
    mLearnedNote.store(msg.NoteNumber());
}

void Oddstep::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  // pick up the editor's changes (never wait for the editor)
  if (mSharedDirty.load(std::memory_order_acquire)) {
    std::unique_lock<std::mutex> lock(mShareLock, std::try_to_lock);
    if (lock.owns_lock()) {
      mAudio = mShared;
      mSharedDirty.store(false, std::memory_order_release);
    }
  }
  // host-automatable settings are the parameters
  mAudio.length = (uint8_t)std::clamp(GetParam(kParamLength)->Int(), 1, odd::kSteps);
  mAudio.swing = (uint8_t)std::clamp(GetParam(kParamSwing)->Int(), 50, 75);
  mAudio.seedLocked = GetParam(kParamSeedLock)->Bool() ? 1 : 0;
  for (int t = 0; t < odd::kTracks; t++) mAudio.tracks[t].mute = t < kUiTracks ? (GetParam(kParamMuteFirst + t)->Bool() ? 1 : 0) : 1;

  const bool playing = GetTransportIsRunning();
  const double tempo = GetTempo() > 0 ? GetTempo() : 120.0;
  mOut.clear();
  mPlayer.Process(mAudio, playing, GetPPQPos(), tempo, nFrames, mOut);
  for (const odd::MidiOut& m : mOut) {
    IMidiMsg msg(m.offset, m.status, m.data1, m.data2);
    SendMidiMsg(msg);
  }
  for (int t = 0; t < odd::kTracks; t++) mPlayhead[t].store(mPlayer.PlayingStep(t), std::memory_order_relaxed);
  mPlaying.store(playing, std::memory_order_relaxed);
  if (playing) mPpqNow.store(GetPPQPos(), std::memory_order_relaxed);
  mTempo.store(tempo, std::memory_order_relaxed);

  // a MIDI effect has no audio, but some hosts still hand us buffers
  for (int c = 0; c < NOutChansConnected(); c++)
    if (outputs && outputs[c]) std::memset(outputs[c], 0, sizeof(sample) * (size_t)nFrames);
}
#endif

// ---------------------------------------------------------------- main thread

void Oddstep::Publish()
{
  {
    std::lock_guard<std::mutex> lock(mShareLock);
    mShared = mPattern;
  }
  mSharedDirty.store(true, std::memory_order_release);
  mRev++;
  if (mOnChanged) mOnChanged();
}

void Oddstep::SyncParamsFromPattern()
{
  auto setIfDiff = [&](int idx, double v) { if (GetParam(idx)->Value() != v) SetParamFromUI(idx, v); };
  setIfDiff(kParamLength, mPattern.length);
  setIfDiff(kParamSwing, mPattern.swing);
  setIfDiff(kParamSeedLock, mPattern.seedLocked);
  for (int t = 0; t < kUiTracks; t++) setIfDiff(kParamMuteFirst + t, mPattern.tracks[t].mute);
}

void Oddstep::SetParamFromUI(int idx, double value)
{
  GetParam(idx)->Set(value);
  BeginInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromUI(idx, GetParam(idx)->GetNormalized());
  EndInformHostOfParamChangeFromUI(idx);
}

void Oddstep::OnParamChange(int idx)
{
  (void)idx; // the editor reads parameters back in OnIdle (this can be called on the audio thread)
}

void Oddstep::Edit(const std::function<void(odd::Pattern&)>& fn, bool undoable)
{
  if (undoable) {
    mUndo.push_back(mPattern);
    if ((int)mUndo.size() > kMaxUndo) mUndo.erase(mUndo.begin());
  }
  fn(mPattern);
  SyncParamsFromPattern();
  Publish();
}

void Oddstep::Undo()
{
  if (mUndo.empty()) return;
  mPattern = mUndo.back();
  mUndo.pop_back();
  SyncParamsFromPattern();
  Publish();
}

void Oddstep::Revert()
{
  if (!mHaveFrozen) return;
  Edit([&](odd::Pattern& p) { p = mFrozen; });
}

void Oddstep::OnIdle()
{
  // parameters the host changed (automation, its own controls)
  bool changed = false;
  auto take = [&](uint8_t& field, double v) { const uint8_t n = (uint8_t)std::lround(v); if (field != n) { field = n; changed = true; } };
  take(mPattern.length, GetParam(kParamLength)->Value());
  take(mPattern.swing, GetParam(kParamSwing)->Value());
  take(mPattern.seedLocked, GetParam(kParamSeedLock)->Value());
  for (int t = 0; t < kUiTracks; t++) take(mPattern.tracks[t].mute, GetParam(kParamMuteFirst + t)->Value());
  if (changed) Publish();

  const int note = mLearnedNote.exchange(-1);
  const int learn = mLearnTrack.load();
  if (note >= 0 && learn >= 0 && learn < odd::kTracks) {
    mLearnTrack.store(-1);
    Edit([&](odd::Pattern& p) { p.tracks[learn].baseNote = (uint8_t)note; });
  }
}

// ---------------------------------------------------------------- dice

static int Clamp(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }

void Oddstep::RandomizeLane(int track, int lane)
{
  Edit([&](odd::Pattern& p) {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    const double a = std::clamp(mAmount, 0.05, 1.0);
    // move v toward a random value in [lo, hi] by the dice amount
    auto nudge = [&](int v, int lo, int hi) { const double target = lo + u(mRng) * (hi - lo); return Clamp((int)std::lround(v + (target - v) * a), lo, hi); };
    const int t0 = track < 0 ? 0 : track, t1 = track < 0 ? kUiTracks : track + 1;
    for (int t = t0; t < t1; t++) {
      odd::Track& tr = p.tracks[t];
      const int len = tr.length ? tr.length : p.length;
      for (int i = 0; i < len; i++) {
        odd::Step& s = tr.steps[i];
        switch (lane) {
        case kLaneNote:
          if (u(mRng) < a) s.on = u(mRng) < 0.4 ? 1 : 0;
          if (s.on) s.chance = (uint8_t)nudge(s.chance, 10, 100);
          break;
        case kLaneVelocity: s.velocity = (uint8_t)nudge(s.velocity, 30, 127); break;
        case kLanePitch: s.pitch = (int8_t)nudge(s.pitch, -7, 14); break;
        case kLanePitchVar: s.pitchVarChance = (uint8_t)nudge(s.pitchVarChance, 0, 100); break;
        case kLanePitchRange: s.pitchRange = (uint8_t)nudge(s.pitchRange, 1, 7); break;
        case kLaneGate: s.gate = (uint8_t)nudge(s.gate, 5, 100); break;
        case kLaneGateVar: s.gateVarChance = (uint8_t)nudge(s.gateVarChance, 0, 100); break;
        case kLaneGateRange: s.gateRange = (uint8_t)nudge(s.gateRange, 0, 50); break;
        // ratchets stay occasional so a pattern doesn't turn into a roll
        case kLaneRatchet: if (u(mRng) < a) s.ratchet = (uint8_t)(u(mRng) < 0.75 ? 1 : 2 + (int)(u(mRng) * 3)); break;
        case kLaneRatchetChance: s.ratchetChance = (uint8_t)nudge(s.ratchetChance, 0, 100); break;
        case kLaneRatchetVar: s.ratchetVarChance = (uint8_t)nudge(s.ratchetVarChance, 0, 60); break;
        }
      }
    }
  });
}

void Oddstep::RandomizeTrack(int track)
{
  // one undo step for the whole track
  mUndo.push_back(mPattern);
  for (int l = 0; l < kNumLanes; l++) {
    if (mPattern.tracks[track].drum && (l == kLanePitch || l == kLanePitchVar || l == kLanePitchRange)) continue;
    RandomizeLane(track, l);
    mUndo.pop_back();
  }
}

void Oddstep::RandomizeAllTracks()
{
  mUndo.push_back(mPattern);
  for (int t = 0; t < kUiTracks; t++)
    for (int l = 0; l < kNumLanes; l++) {
      if (mPattern.tracks[t].drum && (l == kLanePitch || l == kLanePitchVar || l == kLanePitchRange)) continue;
      RandomizeLane(t, l);
      mUndo.pop_back();
    }
}

void Oddstep::RandomizeStep(int track, int step)
{
  Edit([&](odd::Pattern& p) {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    const double a = std::clamp(mAmount, 0.05, 1.0);
    auto nudge = [&](int v, int lo, int hi) { const double target = lo + u(mRng) * (hi - lo); return Clamp((int)std::lround(v + (target - v) * a), lo, hi); };
    odd::Step& s = p.tracks[track].steps[step];
    s.on = 1;
    s.chance = (uint8_t)nudge(s.chance, 10, 100);
    s.velocity = (uint8_t)nudge(s.velocity, 30, 127);
    if (!p.tracks[track].drum) { s.pitch = (int8_t)nudge(s.pitch, -7, 14); s.pitchVarChance = (uint8_t)nudge(s.pitchVarChance, 0, 100); }
    s.gate = (uint8_t)nudge(s.gate, 5, 100);
    s.gateVarChance = (uint8_t)nudge(s.gateVarChance, 0, 100);
    if (u(mRng) < a) s.ratchet = (uint8_t)(u(mRng) < 0.6 ? 1 : 2 + (int)(u(mRng) * 3));
    s.ratchetChance = (uint8_t)nudge(s.ratchetChance, 0, 100);
  });
}

void Oddstep::ClearTrack(int track)
{
  Edit([&](odd::Pattern& p) { for (odd::Step& s : p.tracks[track].steps) s = odd::Step(); });
}

void Oddstep::ToggleCapture()
{
  const double at = SongPosition();
  Edit([at](odd::Pattern& p) { p.capture = !p.capture; if (p.capture) p.captureAt = at; }, false);
}

void Oddstep::NewRoll()
{
  Edit([&](odd::Pattern& p) { p.seed = (uint32_t)mRng() | 1u; });
}

// ---------------------------------------------------------------- pages

void Oddstep::PastePage(int toPage, int track)
{
  if (!mHaveClip || toPage == mClipPage) return;
  Edit([&](odd::Pattern& p) {
    const int t0 = track < 0 ? 0 : track, t1 = track < 0 ? kUiTracks : track + 1;
    for (int t = t0; t < t1; t++)
      for (int i = 0; i < odd::kStepsPerPage; i++)
        p.tracks[t].steps[toPage * odd::kStepsPerPage + i] = mClip.tracks[t].steps[mClipPage * odd::kStepsPerPage + i];
  });
}

void Oddstep::FillAllPages(int fromPage, int track)
{
  Edit([&](odd::Pattern& p) {
    const int t0 = track < 0 ? 0 : track, t1 = track < 0 ? kUiTracks : track + 1;
    for (int t = t0; t < t1; t++)
      for (int pg = 0; pg < odd::kSteps / odd::kStepsPerPage; pg++)
        if (pg != fromPage)
          for (int i = 0; i < odd::kStepsPerPage; i++)
            p.tracks[t].steps[pg * odd::kStepsPerPage + i] = p.tracks[t].steps[fromPage * odd::kStepsPerPage + i];
  });
}

// ---------------------------------------------------------------- MIDI files

bool Oddstep::WriteMidiFile(const char* path, int track)
{
  const std::vector<uint8_t> data = odd::ExportMidi(mPattern, mExportBars, track, HostTempo(), mPattern.capture ? mPattern.captureAt : 0.0);
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  std::fclose(f);
  return ok;
}

std::string Oddstep::TempMidiPath(int track) const
{
  std::error_code ec;
  auto dir = std::filesystem::temp_directory_path(ec);
  char name[64];
  if (track < 0 || ODD_SINGLE) std::snprintf(name, sizeof name, ODD_SINGLE ? "Oddstep One %d bars.mid" : "Oddstep %d bars.mid", mExportBars);
  else std::snprintf(name, sizeof name, "Oddstep %c %d bars.mid", 'A' + track, mExportBars);
  return (dir / name).string();
}

void Oddstep::SetScale(float scale)
{
  mScale = scale;
#if IPLUG_EDITOR
  if (GetUI()) GetUI()->Resize(PLUG_WIDTH, PLUG_HEIGHT, scale);
#endif
}

// ---------------------------------------------------------------- state

bool Oddstep::SerializeState(IByteChunk& chunk) const
{
  const bool ok = SerializeParams(chunk);
  const int version = kStateVersion, size = (int)sizeof(odd::Pattern);
  chunk.Put(&version);
  chunk.Put(&size);
  chunk.PutBytes(&mPattern, size);
  const int exportBars = mExportBars, track = mTrack, page = mPage, tab = mTab;
  const float scale = mScale;
  chunk.Put(&exportBars); chunk.Put(&track); chunk.Put(&page); chunk.Put(&tab); chunk.Put(&scale);
  return ok;
}

int Oddstep::UnserializeState(const IByteChunk& chunk, int startPos)
{
  int pos = UnserializeParams(chunk, startPos);
  int version = 0, size = 0;
  pos = chunk.Get(&version, pos);
  pos = chunk.Get(&size, pos);
  if (pos < 0 || version < 2 || size != (int)sizeof(odd::Pattern)) return pos;   // 1 was never released
  odd::Pattern p;
  pos = chunk.GetBytes(&p, size, pos);
  if (pos < 0) return pos;
  mPattern = p;
  int exportBars = 8, track = 4, page = 0, tab = 1; float scale = 0.75f;
  int q = chunk.Get(&exportBars, pos);
  if (q >= 0) { pos = q; pos = chunk.Get(&track, pos); pos = chunk.Get(&page, pos); pos = chunk.Get(&tab, pos); pos = chunk.Get(&scale, pos); }
  mExportBars = std::clamp(exportBars, 1, 64);
  mTrack = std::clamp(track, 0, kUiTracks - 1);
  mPage = std::clamp(page, 0, 3);
  mTab = std::clamp(tab, 0, 3);
  if (scale > 0.3f && scale < 2.f) mScale = scale;
  // the parameters were restored above and win over the pattern's copy of them
  mPattern.length = (uint8_t)GetParam(kParamLength)->Int();
  mPattern.swing = (uint8_t)GetParam(kParamSwing)->Int();
  mPattern.seedLocked = GetParam(kParamSeedLock)->Bool();
  for (int t = 0; t < kUiTracks; t++) mPattern.tracks[t].mute = GetParam(kParamMuteFirst + t)->Bool();
  mUndo.clear();
  Publish();
  return pos;
}
