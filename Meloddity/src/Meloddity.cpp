// Meloddity - stochastic melody and rhythm generator (MIDI effect, iPlug2)
// SPDX-License-Identifier: MIT
#include "Meloddity.h"
#include "IPlug_include_in_plug_src.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#if IPLUG_EDITOR
#include "ui/BuildUI.h"
#endif

namespace {
constexpr int kStateVersion = 1;
const char* const kKeyNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

std::string NoteText(int n)
{
  n = std::clamp(n, 0, 127);
  return std::string(kKeyNames[n % 12]) + std::to_string(n / 12 - 2);   // middle C (60) is C3, as in Logic and Live
}
}

PLUG_CLASS_NAME::PLUG_CLASS_NAME(const InstanceInfo& info)
: iplug::Plugin(info, MakeConfig(kNumParams, kNumPresets))
, mRng(std::random_device{}())
{
  const mel::Settings d;
  for (int i = 0; i < 12; i++) {
    char name[32];
    if (i == 0) std::snprintf(name, sizeof name, "Note root");
    else std::snprintf(name, sizeof name, "Note +%d", i);
    GetParam(kParamProb0 + i)->InitInt(name, d.prob[i], 0, 100, "%", 0, "Melody");
  }
  auto noteDisplay = [](double v, WDL_String& s) { s.Set(NoteText((int)std::lround(v)).c_str()); };
  GetParam(kParamLow)->InitInt("Low", d.low, 24, 108, "", 0, "Melody");
  GetParam(kParamLow)->SetDisplayFunc(noteDisplay);
  GetParam(kParamHigh)->InitInt("High", d.high, 24, 108, "", 0, "Melody");
  GetParam(kParamHigh)->SetDisplayFunc(noteDisplay);
  GetParam(kParamKey)->InitEnum("Key", d.key, 12, "", 0, "Key");
  for (int i = 0; i < 12; i++) GetParam(kParamKey)->SetDisplayText(i, kKeyNames[i]);
  GetParam(kParamScale)->InitEnum("Scale", d.scale, mel::kNumScales, "", 0, "Key");
  for (int i = 0; i < mel::kNumScales; i++) GetParam(kParamScale)->SetDisplayText(i, mel::ScaleName(i));
  GetParam(kParamTranspose)->InitBool("Transpose from keys", false, "", 0, "Key", "Off", "On");
  GetParam(kParamTransposeCh)->InitEnum("Transpose channel", 0, 17, "", 0, "Key");
  GetParam(kParamTransposeCh)->SetDisplayText(0, "Any");
  for (int c = 1; c <= 16; c++) GetParam(kParamTransposeCh)->SetDisplayText(c, std::to_string(c).c_str());

  GetParam(kParamNoteValue)->InitEnum("Note value", d.noteValue, mel::kNumValues, "", 0, "Rhythm");
  for (int i = 0; i < mel::kNumValues; i++) GetParam(kParamNoteValue)->SetDisplayText(i, mel::NoteValueName(i));
  GetParam(kParamVariation)->InitInt("Variation", d.variation, -100, 100, "%", 0, "Rhythm");
  GetParam(kParamLegato)->InitInt("Legato", d.legato, 0, 100, "%", 0, "Rhythm");
  GetParam(kParamRest)->InitInt("Rest", d.rest, 0, 100, "%", 0, "Rhythm");
  GetParam(kParamTriplets)->InitBool("Triplets", d.triplets, "", 0, "Rhythm", "Off", "On");
  GetParam(kParamAllow32)->InitBool("1/32 notes", d.allow32, "", 0, "Rhythm", "Off", "On");
  GetParam(kParamMelRealtime)->InitBool("Melody realtime", false, "", 0, "Dice", "Off", "On");
  GetParam(kParamRhyRealtime)->InitBool("Rhythm realtime", false, "", 0, "Dice", "Off", "On");

  GetParam(kParamVelocity)->InitInt("Velocity", d.velocity, 1, 127, "", 0, "Velocity");
  GetParam(kParamVelVar)->InitInt("Velocity variation", d.velVar, 0, 64, "", 0, "Velocity");
  GetParam(kParamHarmony)->InitInt("Harmony", d.harmony, 0, 100, "%", 0, "Harmony");
  for (int h = 0; h < mel::kNumHarm; h++) {
    const std::string n = std::string("Harmony ") + mel::HarmName(h);
    GetParam(kParamHarm0 + h)->InitBool(n.c_str(), (d.harmMask >> h) & 1, "", 0, "Harmony", "Off", "On");
  }
  GetParam(kParamLength)->InitInt("Length", d.length, mel::kMinLen, mel::kMaxLen, "", 0, "Pattern");
  GetParam(kParamChannel)->InitInt("MIDI out channel", d.channel, 1, 16, "", 0, "Pattern");

  for (int l = 0; l < mel::kNumLfos; l++) {
    const mel::Lfo& L = d.lfo[l];
    char g[16]; std::snprintf(g, sizeof g, "LFO %d", l + 1);
    auto nm = [&](const char* what) { return std::string(g) + " " + what; };
    GetParam(LfoParam(l, kLfoOn))->InitBool(nm("on").c_str(), L.on, "", 0, g, "Off", "On");
    GetParam(LfoParam(l, kLfoShape))->InitEnum(nm("shape").c_str(), L.shape, mel::kNumShapes, "", 0, g);
    for (int i = 0; i < mel::kNumShapes; i++) GetParam(LfoParam(l, kLfoShape))->SetDisplayText(i, mel::ShapeName(i));
    GetParam(LfoParam(l, kLfoSync))->InitBool(nm("sync").c_str(), L.sync, "", 0, g, "Free", "Sync");
    GetParam(LfoParam(l, kLfoSyncRate))->InitEnum(nm("rate (sync)").c_str(), L.syncRate, mel::kNumSyncRates, "", 0, g);
    for (int i = 0; i < mel::kNumSyncRates; i++) GetParam(LfoParam(l, kLfoSyncRate))->SetDisplayText(i, mel::SyncRateName(i));
    GetParam(LfoParam(l, kLfoHz))->InitDouble(nm("rate (free)").c_str(), L.hz, 0.01, 20.0, 0.01, " Hz", 0, g, IParam::ShapePowCurve(3.0));
    GetParam(LfoParam(l, kLfoAmount))->InitInt(nm("amount").c_str(), L.amount, -100, 100, "%", 0, g);
    GetParam(LfoParam(l, kLfoPhase))->InitInt(nm("phase").c_str(), L.phase, 0, 359, "\xC2\xB0", 0, g);
  }

  mMelSeed = (uint32_t)mRng() | 1u;
  mRhySeed = (uint32_t)mRng() | 1u;
  mLfoSeed = (uint32_t)mRng() | 1u;
  for (auto& m : mMod) m.store(0.0);
  for (auto& m : mLfoNow) m.store(0.0);

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() { return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, mScale); };
  mLayoutFunc = [&](iplug::igraphics::IGraphics* g) {
    if (g->NControls()) return;
    meloddity::ui::BuildUI(g, *this);
  };
#endif
}

mel::Settings MeloddityPlugin::Read() const
{
  mel::Settings s;
  for (int i = 0; i < 12; i++) s.prob[i] = (uint8_t)GetParam(kParamProb0 + i)->Int();
  s.low = (uint8_t)GetParam(kParamLow)->Int();
  s.high = (uint8_t)GetParam(kParamHigh)->Int();
  s.key = (uint8_t)GetParam(kParamKey)->Int();
  s.scale = (uint8_t)GetParam(kParamScale)->Int();
  s.noteValue = (uint8_t)GetParam(kParamNoteValue)->Int();
  s.variation = (int8_t)GetParam(kParamVariation)->Int();
  s.legato = (uint8_t)GetParam(kParamLegato)->Int();
  s.rest = (uint8_t)GetParam(kParamRest)->Int();
  s.triplets = GetParam(kParamTriplets)->Bool();
  s.allow32 = GetParam(kParamAllow32)->Bool();
  s.melRealtime = GetParam(kParamMelRealtime)->Bool();
  s.rhyRealtime = GetParam(kParamRhyRealtime)->Bool();
  s.velocity = (uint8_t)GetParam(kParamVelocity)->Int();
  s.velVar = (uint8_t)GetParam(kParamVelVar)->Int();
  s.harmony = (uint8_t)GetParam(kParamHarmony)->Int();
  s.harmMask = 0;
  for (int h = 0; h < mel::kNumHarm; h++) if (GetParam(kParamHarm0 + h)->Bool()) s.harmMask |= (uint8_t)(1 << h);
  s.length = (uint8_t)GetParam(kParamLength)->Int();
  s.channel = (uint8_t)GetParam(kParamChannel)->Int();
  s.melSeed = mMelSeed.load(std::memory_order_relaxed);
  s.rhySeed = mRhySeed.load(std::memory_order_relaxed);
  s.lfoSeed = mLfoSeed.load(std::memory_order_relaxed);
  for (int l = 0; l < mel::kNumLfos; l++) {
    mel::Lfo& L = s.lfo[l];
    L.on = GetParam(LfoParam(l, kLfoOn))->Bool();
    L.shape = (uint8_t)GetParam(LfoParam(l, kLfoShape))->Int();
    L.sync = GetParam(LfoParam(l, kLfoSync))->Bool();
    L.syncRate = (uint8_t)GetParam(LfoParam(l, kLfoSyncRate))->Int();
    L.hz = (float)GetParam(LfoParam(l, kLfoHz))->Value();
    L.amount = (int8_t)GetParam(LfoParam(l, kLfoAmount))->Int();
    L.phase = (int16_t)GetParam(LfoParam(l, kLfoPhase))->Int();
  }
  return s;
}

// ---------------------------------------------------------------- audio thread

#if IPLUG_DSP
void MeloddityPlugin::OnReset()
{
  mPlayer.Reset(GetSampleRate());
  mOut.reserve(2048);
}

void MeloddityPlugin::ProcessMidiMsg(const IMidiMsg& msg)
{
  // With "Transpose from keys" on, notes on the chosen channel move the melody (the played key becomes the root)
  // and go no further. Everything else passes through, so you can play along.
  const int st = msg.StatusMsg();
  const bool isNote = st == IMidiMsg::kNoteOn || st == IMidiMsg::kNoteOff;
  if (isNote && GetParam(kParamTranspose)->Bool()) {
    const int ch = GetParam(kParamTransposeCh)->Int();
    if (ch == 0 || ch == msg.Channel() + 1) {
      if (st == IMidiMsg::kNoteOn && msg.Velocity() > 0)
        mTranspose.store(mel::TransposeFor(GetParam(kParamKey)->Int(), msg.NoteNumber()), std::memory_order_relaxed);
      return;
    }
  }
  SendMidiMsg(msg);
}

void MeloddityPlugin::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const mel::Settings s = Read();
  const bool playing = GetTransportIsRunning();
  const double tempo = GetTempo() > 0 ? GetTempo() : 120.0;
  const int tr = GetParam(kParamTranspose)->Bool() ? mTranspose.load(std::memory_order_relaxed) : 0;
  mOut.clear();
  mPlayer.Process(s, playing, GetPPQPos(), tempo, tr, nFrames, mOut);
  for (const mel::MidiOut& m : mOut) { IMidiMsg msg(m.offset, m.status, m.data1, m.data2); SendMidiMsg(msg); }

  // for the display
  const double pos = GetPPQPos();
  mTempo.store(tempo, std::memory_order_relaxed);
  mPlaying.store(playing, std::memory_order_relaxed);
  double mod[4];
  mel::Modulated(s, pos, tempo, mod);
  for (int i = 0; i < 4; i++) mMod[i].store(mod[i], std::memory_order_relaxed);
  for (int l = 0; l < mel::kNumLfos; l++) mLfoNow[l].store(mel::LfoValue(s.lfo[l], l, s.lfoSeed, pos, tempo), std::memory_order_relaxed);
  if (playing) {
    const mel::Now now = mel::NowAt(s, tempo, tr, pos);
    mNowPitch.store(now.pitch, std::memory_order_relaxed);
    mNowHarm.store(now.harm, std::memory_order_relaxed);
    mNowVel.store(now.velocity, std::memory_order_relaxed);
    mNowStep.store(now.step, std::memory_order_relaxed);
    mNowTied.store(now.tied, std::memory_order_relaxed);
    mNowRest.store(now.rest, std::memory_order_relaxed);
  }
  for (int c = 0; c < NOutChansConnected(); c++)
    if (outputs && outputs[c]) std::memset(outputs[c], 0, sizeof(sample) * (size_t)nFrames);
}
#endif

MeloddityPlugin::Shown MeloddityPlugin::NowShown() const
{
  Shown s;
  s.playing = mPlaying.load(std::memory_order_relaxed);
  if (!s.playing) return s;
  s.pitch = mNowPitch.load(std::memory_order_relaxed);
  s.harm = mNowHarm.load(std::memory_order_relaxed);
  s.velocity = mNowVel.load(std::memory_order_relaxed);
  s.step = mNowStep.load(std::memory_order_relaxed);
  s.tied = mNowTied.load(std::memory_order_relaxed);
  s.rest = mNowRest.load(std::memory_order_relaxed);
  return s;
}

// ---------------------------------------------------------------- main thread

void MeloddityPlugin::SetParamFromUI(int idx, double v)
{
  if (GetParam(idx)->Value() == v) return;
  GetParam(idx)->Set(v);
  BeginInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromUI(idx, GetParam(idx)->GetNormalized());
  EndInformHostOfParamChangeFromUI(idx);
  SendParameterValueFromDelegate(idx, GetParam(idx)->GetNormalized(), true);   // the panel shows it
}

// The dice set the controls to new, musical values (so you can see and tweak what they rolled) and roll new
// random numbers for the notes.
void MeloddityPlugin::DiceMelody()
{
  // faders: the root always likely; other notes of the scale often; notes outside it seldom and quietly
  std::uniform_real_distribution<double> u(0.0, 1.0);
  const int scale = GetParam(kParamScale)->Int();
  for (int i = 0; i < 12; i++) {
    double v;
    if (i == 0) v = 60 + u(mRng) * 40;
    else if (mel::InScale(scale, i)) v = u(mRng) < 0.3 ? 0 : 15 + u(mRng) * 85;
    else v = u(mRng) < 0.85 ? 0 : 5 + u(mRng) * 20;
    SetParamFromUI(kParamProb0 + i, std::round(v));
  }
  // range: from C1-C3 up, one to two and a half octaves wide
  const int low = 36 + (int)(u(mRng) * 25);
  const int high = std::min(96, low + 12 + (int)(u(mRng) * 19));
  SetParamFromUI(kParamLow, low);
  SetParamFromUI(kParamHigh, high);
  mMelSeed = (uint32_t)mRng() | 1u;
  mRev++;
}

void MeloddityPlugin::DiceRhythm()
{
  std::uniform_real_distribution<double> u(0.0, 1.0);
  const double nv = u(mRng);   // mostly 1/16 and 1/8
  SetParamFromUI(kParamNoteValue, nv < 0.5 ? mel::kV16 : nv < 0.8 ? mel::kV8 : nv < 0.9 ? mel::kV4 : mel::kV32);
  SetParamFromUI(kParamVariation, u(mRng) < 0.35 ? 0.0 : std::round(-60 + u(mRng) * 120));
  SetParamFromUI(kParamLegato, std::round(u(mRng) * 60));
  SetParamFromUI(kParamRest, std::round(u(mRng) * 40));
  mRhySeed = (uint32_t)mRng() | 1u;
  mRev++;
}

void MeloddityPlugin::DiceLfos()
{
  // musical ranges: shapes all ways, synced rates from 1/4 to 8 bars, free rates 0.05-4 Hz, amounts up to
  // three quarters either way
  std::uniform_real_distribution<double> u(0.0, 1.0);
  for (int l = 0; l < mel::kNumLfos; l++) {
    SetParamFromUI(LfoParam(l, kLfoShape), std::floor(u(mRng) * mel::kNumShapes));
    SetParamFromUI(LfoParam(l, kLfoSync), u(mRng) < 0.75 ? 1.0 : 0.0);
    SetParamFromUI(LfoParam(l, kLfoSyncRate), mel::kR4 + std::floor(u(mRng) * (mel::kR8Bars - mel::kR4 + 1)));
    SetParamFromUI(LfoParam(l, kLfoHz), std::round(0.05 * std::pow(80.0, u(mRng)) * 100.0) / 100.0);
    double a = 10 + u(mRng) * 65; if (u(mRng) < 0.4) a = -a;
    SetParamFromUI(LfoParam(l, kLfoAmount), std::round(a));
    SetParamFromUI(LfoParam(l, kLfoPhase), std::floor(u(mRng) * 8) * 45);
  }
  mLfoSeed = (uint32_t)mRng() | 1u;
  mRev++;
}

void MeloddityPlugin::DiceAll() { DiceMelody(); DiceRhythm(); DiceLfos(); }

bool MeloddityPlugin::WriteMidiFile(const char* path)
{
  const mel::Settings s = Read();
  const int tr = GetParam(kParamTranspose)->Bool() ? mTranspose.load(std::memory_order_relaxed) : 0;
  const auto data = mel::ExportMidi(s, mExportBars, HostTempo(), tr);
  FILE* f = std::fopen(path, "wb");
  if (!f) return false;
  const bool ok = std::fwrite(data.data(), 1, data.size(), f) == data.size();
  std::fclose(f);
  return ok;
}

std::string MeloddityPlugin::TempMidiPath() const
{
  std::error_code ec;
  auto dir = std::filesystem::temp_directory_path(ec);
  char name[48]; std::snprintf(name, sizeof name, "Meloddity %d bars.mid", mExportBars);
  return (dir / name).string();
}

void MeloddityPlugin::SetScale(float scale)
{
  mScale = scale;
#if IPLUG_EDITOR
  if (GetUI()) GetUI()->Resize(PLUG_WIDTH, PLUG_HEIGHT, scale);
#endif
}

// ---------------------------------------------------------------- state

bool MeloddityPlugin::SerializeState(IByteChunk& chunk) const
{
  const bool ok = SerializeParams(chunk);
  const int version = kStateVersion;
  const uint32_t ms = mMelSeed, rs = mRhySeed, ls = mLfoSeed;
  const int bars = mExportBars, tr = mTranspose; const float scale = mScale;
  chunk.Put(&version); chunk.Put(&ms); chunk.Put(&rs); chunk.Put(&ls);
  chunk.Put(&bars); chunk.Put(&tr); chunk.Put(&scale);
  return ok;
}

int MeloddityPlugin::UnserializeState(const IByteChunk& chunk, int startPos)
{
  int pos = UnserializeParams(chunk, startPos);
  int version = 0;
  pos = chunk.Get(&version, pos);
  if (pos < 0 || version < 1) return pos;
  uint32_t ms = 0, rs = 0, ls = 0; int bars = 4, tr = 0; float scale = 0.75f;
  pos = chunk.Get(&ms, pos); pos = chunk.Get(&rs, pos); pos = chunk.Get(&ls, pos);
  pos = chunk.Get(&bars, pos); pos = chunk.Get(&tr, pos); pos = chunk.Get(&scale, pos);
  if (pos < 0) return pos;
  mMelSeed = ms; mRhySeed = rs; mLfoSeed = ls;
  mExportBars = std::clamp(bars, 1, 64);
  mTranspose = std::clamp(tr, -6, 6);
  if (scale > 0.3f && scale < 2.f) mScale = scale;
  mRev++;
  return pos;
}
