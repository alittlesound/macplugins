// OddArp - probability arpeggiator (MIDI effect, iPlug2)
// SPDX-License-Identifier: MIT
#include "OddArp.h"
#include "IPlug_include_in_plug_src.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#if IPLUG_EDITOR
#include "ui/ArpUI.h"
#endif

namespace {
constexpr int kStateVersion = 1;
constexpr int kMaxUndo = 64;
}

PLUG_CLASS_NAME::PLUG_CLASS_NAME(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  GetParam(kParamMode)->InitEnum("Mode", oarp::kUp, oarp::kNumModes);
  for (int i = 0; i < oarp::kNumModes; i++) GetParam(kParamMode)->SetDisplayText(i, oarp::ModeName(i));
  GetParam(kParamRate)->InitEnum("Rate", oarp::k16, oarp::kNumRates);
  for (int i = 0; i < oarp::kNumRates; i++) GetParam(kParamRate)->SetDisplayText(i, oarp::RateName(i));
  GetParam(kParamOctaves)->InitInt("Octaves", 1, 1, 4);
  GetParam(kParamGate)->InitInt("Gate", 60, 5, 100, "%");
  GetParam(kParamHold)->InitBool("Hold", false, "", 0, "", "Off", "On");
  GetParam(kParamSeedLock)->InitBool("Seed Lock", false, "", 0, "", "Off", "On");
  mSettings.seed = (uint32_t)mRng() | 1u;
  mShared = mSettings;
  mAudio = mSettings;

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, mScale); };
  mLayoutFunc = [&](iplug::igraphics::IGraphics* g) {
    if (g->NControls()) return;
    oddarp::ui::BuildUI(g, *this);
  };
#endif
}

// ---------------------------------------------------------------- audio thread

#if IPLUG_DSP
void OddArpPlugin::OnReset()
{
  mPlayer.Reset(GetSampleRate());
  mOut.reserve(2048);
}

void OddArpPlugin::ProcessMidiMsg(const IMidiMsg& msg)
{
  // notes are what the arp plays; everything else passes through
  const int st = msg.StatusMsg();
  if (st == IMidiMsg::kNoteOn && msg.Velocity() > 0) mPlayer.NoteOn((uint8_t)(msg.Channel() + 1), (uint8_t)msg.NoteNumber(), (uint8_t)msg.Velocity(), 0);
  else if (st == IMidiMsg::kNoteOff || (st == IMidiMsg::kNoteOn && msg.Velocity() == 0)) mPlayer.NoteOff((uint8_t)(msg.Channel() + 1), (uint8_t)msg.NoteNumber());
  else SendMidiMsg(msg);
}

void OddArpPlugin::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  if (mSharedDirty.load(std::memory_order_acquire)) {
    std::unique_lock<std::mutex> lock(mShareLock, std::try_to_lock);
    if (lock.owns_lock()) { mAudio = mShared; mSharedDirty.store(false, std::memory_order_release); }
  }
  mAudio.mode = (uint8_t)GetParam(kParamMode)->Int();
  mAudio.rate = (uint8_t)GetParam(kParamRate)->Int();
  mAudio.octaves = (uint8_t)GetParam(kParamOctaves)->Int();
  mAudio.gate = (uint8_t)GetParam(kParamGate)->Int();
  mAudio.hold = GetParam(kParamHold)->Bool() ? 1 : 0;
  mAudio.seedLocked = GetParam(kParamSeedLock)->Bool() ? 1 : 0;

  const bool playing = GetTransportIsRunning();
  const double tempo = GetTempo() > 0 ? GetTempo() : 120.0;
  mOut.clear();
  mPlayer.Process(mAudio, playing, GetPPQPos(), tempo, nFrames, mOut);
  for (const oarp::MidiOut& m : mOut) { IMidiMsg msg(m.offset, m.status, m.data1, m.data2); SendMidiMsg(msg); }
  mLaneStep.store(mPlayer.LaneStep(), std::memory_order_relaxed);
  mTempo.store(tempo, std::memory_order_relaxed);
  mPos.store(mPlayer.Position(), std::memory_order_relaxed);
  {
    std::unique_lock<std::mutex> lock(mHeldLock, std::try_to_lock);
    if (lock.owns_lock()) {
      mNumHeld = mPlayer.Held(mHeld, oarp::kMaxHeld);
      if (mNumHeld > 0) { std::copy(mHeld, mHeld + mNumHeld, mLastChord); mNumLastChord = mNumHeld; }
    }
  }
  for (int c = 0; c < NOutChansConnected(); c++)
    if (outputs && outputs[c]) std::memset(outputs[c], 0, sizeof(sample) * (size_t)nFrames);
}
#endif

// ---------------------------------------------------------------- main thread

void OddArpPlugin::Publish()
{
  { std::lock_guard<std::mutex> lock(mShareLock); mShared = mSettings; }
  mSharedDirty.store(true, std::memory_order_release);
  mRev++;
}

void OddArpPlugin::SetParamFromUI(int idx, double v)
{
  if (GetParam(idx)->Value() == v) return;
  GetParam(idx)->Set(v);
  BeginInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromUI(idx, GetParam(idx)->GetNormalized());
  EndInformHostOfParamChangeFromUI(idx);
}

void OddArpPlugin::SyncParams()
{
  SetParamFromUI(kParamMode, mSettings.mode);
  SetParamFromUI(kParamRate, mSettings.rate);
  SetParamFromUI(kParamOctaves, mSettings.octaves);
  SetParamFromUI(kParamGate, mSettings.gate);
  SetParamFromUI(kParamHold, mSettings.hold);
  SetParamFromUI(kParamSeedLock, mSettings.seedLocked);
}

void OddArpPlugin::Edit(const std::function<void(oarp::Settings&)>& fn, bool undoable)
{
  if (undoable) { mUndo.push_back(mSettings); if ((int)mUndo.size() > kMaxUndo) mUndo.erase(mUndo.begin()); }
  fn(mSettings);
  SyncParams();
  Publish();
}

void OddArpPlugin::Undo()
{
  if (mUndo.empty()) return;
  mSettings = mUndo.back(); mUndo.pop_back();
  SyncParams();
  Publish();
}

void OddArpPlugin::OnIdle()
{
  // host automation of the parameters
  bool changed = false;
  auto take = [&](uint8_t& f, int v) { if (f != (uint8_t)v) { f = (uint8_t)v; changed = true; } };
  take(mSettings.mode, GetParam(kParamMode)->Int());
  take(mSettings.rate, GetParam(kParamRate)->Int());
  take(mSettings.octaves, GetParam(kParamOctaves)->Int());
  take(mSettings.gate, GetParam(kParamGate)->Int());
  take(mSettings.hold, GetParam(kParamHold)->Bool());
  take(mSettings.seedLocked, GetParam(kParamSeedLock)->Bool());
  if (changed) Publish();
  static int lastStep = -2;
  const int ls = LaneStep();
  if (ls != lastStep) { lastStep = ls; mRev++; }
}

int OddArpPlugin::HeldNotes(oarp::Held* out, int max) const
{
  std::lock_guard<std::mutex> lock(mHeldLock);
  const int n = std::min(max, mNumHeld);
  std::copy(mHeld, mHeld + n, out);
  return n;
}

void OddArpPlugin::ToggleCapture()
{
  const double at = mPos.load(std::memory_order_relaxed);
  Edit([at](oarp::Settings& s) { s.capture = !s.capture; if (s.capture) s.captureAt = at; }, false);
}

void OddArpPlugin::NewRoll() { Edit([&](oarp::Settings& s) { s.seed = (uint32_t)mRng() | 1u; }); }

// ---------------------------------------------------------------- dice

void OddArpPlugin::RandomizeGroup(int group)
{
  Edit([&](oarp::Settings& s) {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    const double a = std::clamp(mAmount, 0.05, 1.0);
    auto nudge = [&](int v, int lo, int hi) { const double t = lo + u(mRng) * (hi - lo); return std::clamp((int)std::lround(v + (t - v) * a), lo, hi); };
    switch (group) {
    case kGroupNote: s.noteChance = (uint8_t)nudge(s.noteChance, 40, 100); s.velocityVar = (uint8_t)nudge(s.velocityVar, 0, 30); break;
    case kGroupJump:
      s.jumpChance = (uint8_t)nudge(s.jumpChance, 0, 60);
      s.jumpMin = (int8_t)nudge(s.jumpMin, -2, 0); s.jumpMax = (int8_t)nudge(s.jumpMax, 0, 2);
      break;
    case kGroupRatchet: {
      s.ratchetChance = (uint8_t)nudge(s.ratchetChance, 0, 60);
      const int lo = nudge(s.repMin, 2, 5), hi = nudge(s.repMax, lo, 8);
      s.repMin = (uint8_t)lo; s.repMax = (uint8_t)std::max(lo, hi);
      if (u(mRng) < a) s.ratchetType = (uint8_t)(u(mRng) * oarp::kNumRatchetTypes);
      break;
    }
    case kGroupGate: {
      s.gateChance = (uint8_t)nudge(s.gateChance, 0, 80);
      const int lo = nudge(s.gateMin, 5, 60), hi = nudge(s.gateMax, lo, 100);
      s.gateMin = (uint8_t)lo; s.gateMax = (uint8_t)std::max(lo, hi);
      break;
    }
    }
  });
}

void OddArpPlugin::RandomizeLane(int lane)
{
  Edit([&](oarp::Settings& s) {
    std::uniform_real_distribution<double> u(0.0, 1.0);
    const double a = std::clamp(mAmount, 0.05, 1.0);
    auto nudge = [&](int v, int lo, int hi) { const double t = lo + u(mRng) * (hi - lo); return std::clamp((int)std::lround(v + (t - v) * a), lo, hi); };
    s.laneMute &= (uint16_t)~(1u << lane);   // a rolled lane is in use
    for (int i = 0; i < std::clamp<int>(s.laneSteps, 1, oarp::kLaneSteps); i++) {
      oarp::LaneStep& L = s.lanes[i];
      switch (lane) {
      case oarp::kLNote: L.note = (uint8_t)nudge(L.note, 20, 100); break;
      case oarp::kLOctave: if (u(mRng) < a) L.octave = (int8_t)(u(mRng) < 0.6 ? 0 : (u(mRng) < 0.5 ? -1 : 1)); break;
      case oarp::kLJump: L.jump = (uint8_t)nudge(L.jump, 0, 100); break;
      case oarp::kLRatchet: L.ratchet = (uint8_t)nudge(L.ratchet, 0, 100); break;
      case oarp::kLRepeats: { const int lo = nudge(L.repMin, 2, 5), hi = nudge(L.repMax, lo, 8); L.repMin = (uint8_t)lo; L.repMax = (uint8_t)std::max(lo, hi); break; }
      case oarp::kLGate: L.gate = (uint8_t)nudge(L.gate, 10, 100); break;
      case oarp::kLGateChance: L.gateChance = (uint8_t)nudge(L.gateChance, 0, 100); break;
      case oarp::kLVelocity: L.velocity = (uint8_t)nudge(L.velocity, 40, 100); break;
      }
    }
  });
}

void OddArpPlugin::ResetLanes()
{
  Edit([](oarp::Settings& s) {
    const oarp::Settings d;
    for (int i = 0; i < oarp::kLaneSteps; i++) s.lanes[i] = d.lanes[i];
    s.laneMute = d.laneMute;
  });
}

// ---------------------------------------------------------------- files

bool OddArpPlugin::WriteMidiFile(const char* path)
{
  oarp::Held chord[oarp::kMaxHeld];
  int n;
  {
    std::lock_guard<std::mutex> lock(mHeldLock);
    n = mNumLastChord;
    std::copy(mLastChord, mLastChord + n, chord);
  }
  if (n == 0) { chord[0] = { 60, 100, 1, 1 }; chord[1] = { 64, 100, 1, 2 }; chord[2] = { 67, 100, 1, 3 }; n = 3; }   // nothing played yet: C major
  const auto data = oarp::ExportMidi(mSettings, chord, n, mExportBars, HostTempo(), mSettings.capture ? mSettings.captureAt : 0.0);
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  std::fclose(f);
  return ok;
}

std::string OddArpPlugin::TempMidiPath() const
{
  std::error_code ec;
  auto dir = std::filesystem::temp_directory_path(ec);
  char name[48]; std::snprintf(name, sizeof name, "OddArp %d bars.mid", mExportBars);
  return (dir / name).string();
}

void OddArpPlugin::SetScale(float scale)
{
  mScale = scale;
#if IPLUG_EDITOR
  if (GetUI()) GetUI()->Resize(PLUG_WIDTH, PLUG_HEIGHT, scale);
#endif
}

// ---------------------------------------------------------------- state

bool OddArpPlugin::SerializeState(IByteChunk& chunk) const
{
  const bool ok = SerializeParams(chunk);
  const int version = kStateVersion, size = (int)sizeof(oarp::Settings);
  chunk.Put(&version); chunk.Put(&size);
  chunk.PutBytes(&mSettings, size);
  const int bars = mExportBars, tab = mTab, page = mPage; const float scale = mScale;
  chunk.Put(&bars); chunk.Put(&tab); chunk.Put(&page); chunk.Put(&scale);
  return ok;
}

int OddArpPlugin::UnserializeState(const IByteChunk& chunk, int startPos)
{
  int pos = UnserializeParams(chunk, startPos);
  int version = 0, size = 0;
  pos = chunk.Get(&version, pos);
  pos = chunk.Get(&size, pos);
  if (pos < 0 || version < 1 || size != (int)sizeof(oarp::Settings)) return pos;
  oarp::Settings s;
  pos = chunk.GetBytes(&s, size, pos);
  if (pos < 0) return pos;
  mSettings = s;
  int bars = 4, tab = 2, page = 0; float scale = 0.75f;
  int q = chunk.Get(&bars, pos);
  if (q >= 0) { pos = q; pos = chunk.Get(&tab, pos); pos = chunk.Get(&page, pos); pos = chunk.Get(&scale, pos); }
  mExportBars = std::clamp(bars, 1, 64); mTab = std::clamp(tab, 0, 4); mPage = std::clamp(page, 0, 1);
  if (scale > 0.3f && scale < 2.f) mScale = scale;
  // the parameters were restored above and win
  mSettings.mode = (uint8_t)GetParam(kParamMode)->Int();
  mSettings.rate = (uint8_t)GetParam(kParamRate)->Int();
  mSettings.octaves = (uint8_t)GetParam(kParamOctaves)->Int();
  mSettings.gate = (uint8_t)GetParam(kParamGate)->Int();
  mSettings.hold = GetParam(kParamHold)->Bool();
  mSettings.seedLocked = GetParam(kParamSeedLock)->Bool();
  mUndo.clear();
  Publish();
  return pos;
}
