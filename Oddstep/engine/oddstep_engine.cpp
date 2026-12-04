// Oddstep - probability step sequencer engine
// SPDX-License-Identifier: MIT
#include "oddstep_engine.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>

namespace odd {

// ---------------------------------------------------------------- scales

struct ScaleDef { const char* name; uint16_t mask; };
static uint16_t M(std::initializer_list<int> iv) { uint16_t m = 0; for (int i : iv) m |= (uint16_t)(1u << i); return m; }
static const ScaleDef* Scales()
{
  static const ScaleDef s[kNumScales] = {
    { "Major", M({ 0, 2, 4, 5, 7, 9, 11 }) },
    { "Natural minor", M({ 0, 2, 3, 5, 7, 8, 10 }) },
    { "Harmonic minor", M({ 0, 2, 3, 5, 7, 8, 11 }) },
    { "Melodic minor", M({ 0, 2, 3, 5, 7, 9, 11 }) },
    { "Dorian", M({ 0, 2, 3, 5, 7, 9, 10 }) },
    { "Phrygian", M({ 0, 1, 3, 5, 7, 8, 10 }) },
    { "Lydian", M({ 0, 2, 4, 6, 7, 9, 11 }) },
    { "Mixolydian", M({ 0, 2, 4, 5, 7, 9, 10 }) },
    { "Locrian", M({ 0, 1, 3, 5, 6, 8, 10 }) },
    { "Major pentatonic", M({ 0, 2, 4, 7, 9 }) },
    { "Minor pentatonic", M({ 0, 3, 5, 7, 10 }) },
    { "Blues", M({ 0, 3, 5, 6, 7, 10 }) },
    { "Whole tone", M({ 0, 2, 4, 6, 8, 10 }) },
    { "Chromatic", 0xFFF },
    { "Custom", 0 },
  };
  return s;
}

const char* ScaleName(int scale) { return Scales()[std::clamp(scale, 0, kNumScales - 1)].name; }

uint16_t ScaleMask(int scale, uint16_t customMask)
{
  scale = std::clamp(scale, 0, kNumScales - 1);
  uint16_t m = scale == kNumScales - 1 ? customMask : Scales()[scale].mask;
  return (uint16_t)((m & 0xFFF) | 1); // the root is always in
}

int DegreeToNote(int baseNote, int root, uint16_t mask, int degree)
{
  int iv[12], n = 0;
  for (int i = 0; i < 12; i++) if (mask & (1 << i)) iv[n++] = i;
  if (n == 0) { iv[0] = 0; n = 1; }
  const int anchor = baseNote - (((baseNote - root) % 12) + 12) % 12;
  const int oct = degree >= 0 ? degree / n : -((-degree + n - 1) / n);
  const int idx = degree - oct * n;
  return std::clamp(anchor + iv[idx] + 12 * oct, 0, 127);
}

double StepsPerQuarter(int division)
{
  static const double k[kNumDivisions] = { 8.0, 6.0, 4.0, 3.0, 2.0, 1.0 };
  return k[std::clamp(division, 0, kNumDivisions - 1)];
}

// ---------------------------------------------------------------- dice

static uint64_t Mix(uint64_t x)
{
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}

// a roll in [0, 1) for one decision about one step pass
static double Roll(uint32_t seed, int track, int64_t key, int what)
{
  const uint64_t h = Mix(Mix(Mix((uint64_t)seed * 0x100000001B3ull + (uint64_t)track) ^ (uint64_t)key) + (uint64_t)what);
  return (double)(h >> 11) * (1.0 / 9007199254740992.0);
}

enum { kRollNote = 1, kRollPitch, kRollPitchAmt, kRollGate, kRollGateAmt, kRollRatchet, kRollRatchetVar, kRollRatchetAmt, kRollDir, kRollSlip };

static int TrackLength(const Pattern& p, const Track& t)
{
  const int len = t.length ? t.length : p.length;
  return std::clamp(len, 1, kSteps);
}

static int CycleLength(const Track& t, int len)
{
  return (t.direction == kPendulum && len > 1) ? 2 * len - 2 : len;
}

int StepForCount(const Pattern& p, int track, int64_t count)
{
  if (count < 0) return -1;
  const Track& t = p.tracks[track];
  const int len = TrackLength(p, t);
  const int64_t c = count % CycleLength(t, len);
  switch (t.direction) {
  case kBackward: return len - 1 - (int)c;
  case kPendulum: return c < len ? (int)c : (int)(2 * len - 2 - c);
  case kRandom: {
    const int64_t key = p.seedLocked ? c : count;
    return std::min(len - 1, (int)(Roll(p.seed, track, key, kRollDir) * len));
  }
  default: return (int)c;
  }
}

int64_t CapturedCount(const Pattern& p, int track, int64_t count)
{
  if (!p.capture || count < 0) return count;
  const int64_t n = std::clamp<int>(p.captureLen, 2, kSteps);
  const int64_t anchor = (int64_t)std::floor(p.captureAt * StepsPerQuarter(p.tracks[track].division) + 1e-9);
  if (count < anchor) return count;
  const int64_t pos = (count - anchor) % n;
  int64_t m = anchor - n + pos;
  if (m < 0) m = pos;                                        // captured before n steps had played
  // Slip: after the first pass, a captured step sometimes plays fresh dice (only for that pass)
  if (p.slip > 0 && count >= anchor + n && Roll(p.seed, track, count, kRollSlip) * 100.0 < p.slip) return count;
  return m;
}

// ---------------------------------------------------------------- notes

void CollectNotes(const Pattern& p, double fromPpq, double toPpq, std::vector<NoteEvent>& out, const ScaleState* scale)
{
  if (toPpq <= fromPpq) return;
  const ScaleState ss = scale ? *scale : ScaleState{ p.root, p.scale, p.customMask };
  for (int ti = 0; ti < kTracks; ti++) {
    const Track& t = p.tracks[ti];
    if (t.mute) continue;
    const double spq = StepsPerQuarter(t.division);
    const double stepLen = 1.0 / spq;
    const int swing = std::clamp<int>(t.swing < 0 ? p.swing : t.swing, 50, 75);
    const double swingDelay = (swing - 50) / 50.0; // in steps, on every second step
    const int len = TrackLength(p, t);
    const int cycle = CycleLength(t, len);
    const uint16_t mask = ScaleMask(t.scale < 0 ? ss.scale : t.scale, ss.customMask);
    // a step can sound from half a step early to a step and a half late (swing + nudge)
    const int64_t c0 = (int64_t)std::floor(fromPpq * spq) - 2;
    const int64_t c1 = (int64_t)std::ceil(toPpq * spq) + 1;
    const uint16_t lm = t.laneMute;
    auto muted = [lm](int lane) { return (lm >> lane) & 1; };
    for (int64_t c = std::max<int64_t>(0, c0); c <= c1; c++) {
      const int64_t m = CapturedCount(p, ti, c);            // what this tick replays (Capture), else c
      const int si = StepForCount(p, ti, m);
      if (si < 0) continue;
      const Step& s = t.steps[si];
      if (!s.on) continue;
      const int64_t key = p.seedLocked ? m % cycle : m;
      const double stepStart = c * stepLen;
      const double offsetSteps = ((c & 1) ? swingDelay : 0.0) + std::clamp<int>(s.nudge, -50, 50) / 100.0;
      const double onPpq = std::max(0.0, stepStart + offsetSteps * stepLen);
      if (onPpq < fromPpq || onPpq >= toPpq) continue;
      if (!muted(kLaneNote) && Roll(p.seed, ti, key, kRollNote) * 100.0 >= s.chance) continue;

      int note = 0;
      if (t.drum) note = t.baseNote;
      else {
        int degree = muted(kLanePitch) ? 0 : s.pitch;
        if (!muted(kLanePitchVar) && !muted(kLanePitchRange) &&
            Roll(p.seed, ti, key, kRollPitch) * 100.0 < s.pitchVarChance && s.pitchRange > 0) {
          const int r = std::clamp<int>(s.pitchRange, 1, 7);
          int move = 1 + (int)(Roll(p.seed, ti, key, kRollPitchAmt) * 2 * r); // 1..2r
          move = move <= r ? -move : move - r;                                  // -r..-1, 1..r
          degree += move;
        }
        note = DegreeToNote(t.baseNote, ss.root, mask, degree);
      }

      double gate = muted(kLaneGate) ? 50.0 : std::clamp<int>(s.gate, 5, 100);
      if (!muted(kLaneGateVar) && !muted(kLaneGateRange) &&
          Roll(p.seed, ti, key, kRollGate) * 100.0 < s.gateVarChance && s.gateRange > 0) {
        const double a = Roll(p.seed, ti, key, kRollGateAmt) * 2.0 - 1.0;
        gate = std::clamp(gate + a * std::clamp<int>(s.gateRange, 0, 50), 5.0, 100.0);
      }
      double noteLen = s.tie ? stepLen * 1.02 : stepLen * gate / 100.0;

      int hits = 1;
      const bool ratchetVarOn = !muted(kLaneRatchetVar);
      if (muted(kLaneRatchet)) {
        // repeats lane off: no ratchets
      } else if (s.ratchet > 1 && (muted(kLaneRatchetChance) || Roll(p.seed, ti, key, kRollRatchet) * 100.0 < s.ratchetChance)) {
        hits = std::clamp<int>(s.ratchet, 1, 4);
        if (ratchetVarOn && Roll(p.seed, ti, key, kRollRatchetVar) * 100.0 < s.ratchetVarChance) {
          int other = 2 + (int)(Roll(p.seed, ti, key, kRollRatchetAmt) * 2); // 2 or 3, then skip `hits`
          if (other >= hits) other++;
          hits = std::min(other, 4);
        }
      } else if (ratchetVarOn && s.ratchet <= 1 && s.ratchetVarChance > 0 &&
                 Roll(p.seed, ti, key, kRollRatchetVar) * 100.0 < s.ratchetVarChance) {
        hits = 2 + (int)(Roll(p.seed, ti, key, kRollRatchetAmt) * 3); // 2-4
      }

      const uint8_t vel = muted(kLaneVelocity) ? 100 : (uint8_t)std::clamp<int>(s.velocity, 1, 127);
      if (hits == 1) {
        out.push_back({ onPpq, noteLen, t.channel, (uint8_t)note, vel, (uint8_t)ti });
        continue;
      }
      auto shape = [&](double x) {
        switch (s.ratchetType) {
        case kAccel: return std::sqrt(x);   // gaps shrink
        case kDecel: return x * x;          // gaps grow
        default: return x;
        }
      };
      for (int h = 0; h < hits; h++) {
        const double a = shape((double)h / hits) * stepLen;
        const double b = shape((double)(h + 1) / hits) * stepLen;
        const double l = std::max(stepLen * 0.02, std::min(noteLen, (b - a) * 0.8));
        out.push_back({ onPpq + a, l, t.channel, (uint8_t)note, vel, (uint8_t)ti });
      }
    }
  }
  std::sort(out.begin(), out.end(), [](const NoteEvent& a, const NoteEvent& b) {
    return a.ppq != b.ppq ? a.ppq < b.ppq : a.track < b.track;
  });
}

// ---------------------------------------------------------------- real-time player

void Player::Reset(double sampleRate)
{
  mSampleRate = sampleRate > 0 ? sampleRate : 44100.0;
  mHeld.clear();
  mHeld.reserve(256);
  mScratch.reserve(512);
  mPending.clear();
  mPending.reserve(512);
  mExpectedPpq = -1.0;
  mWasPlaying = false;
  for (int& p : mPlayhead) p = -1;
}

void Player::AllNotesOff(std::vector<MidiOut>& out, int offset)
{
  for (const Held& h : mHeld) out.push_back({ offset, (uint8_t)(0x80 | ((h.channel - 1) & 15)), h.note, 0 });
  mHeld.clear();
}

void Player::Process(const Pattern& p, bool playing, double ppqStart, double tempo, int nFrames, std::vector<MidiOut>& out)
{
  const ScaleState want = { p.root, p.scale, p.customMask };
  const bool scaleDiffers = !mHaveScale || want.root != mScale.root || want.scale != mScale.scale || want.customMask != mScale.customMask;

  if (!playing || nFrames <= 0 || tempo <= 0) {
    if (mWasPlaying) AllNotesOff(out, 0);
    mPending.clear();
    mWasPlaying = false;
    mExpectedPpq = -1.0;
    for (int& ph : mPlayhead) ph = -1;
    if (scaleDiffers) { mScale = want; mHaveScale = true; }
    return;
  }
  const double ppqPerSample = tempo / 60.0 / mSampleRate;
  const double ppqEnd = ppqStart + nFrames * ppqPerSample;
  // a jump (loop, locate, first block): stop what is sounding. A small mismatch between blocks (host
  // drift, rounding) is not a jump: notes are taken from where the last block ended, so none are lost.
  const bool jump = mExpectedPpq < 0 || std::fabs(ppqStart - mExpectedPpq) > std::max(2.0 * ppqPerSample, 0.5 * nFrames * ppqPerSample) + 1e-9;
  if (jump) { AllNotesOff(out, 0); mPending.clear(); }
  const double ppqFrom = jump ? ppqStart : mExpectedPpq;
  mWasPlaying = true;
  mExpectedPpq = ppqEnd;

  if (scaleDiffers) {
    const bool barCrossed = std::floor(ppqStart / 4.0) != std::floor(ppqEnd / 4.0) || std::fmod(ppqStart, 4.0) < 1e-9;
    if (!p.scaleAtNextBar || !mHaveScale || barCrossed) { mScale = want; mHaveScale = true; }
  }

  auto offsetOf = [&](double ppq) { return std::clamp((int)std::floor((ppq - ppqStart) / ppqPerSample), 0, nFrames - 1); };

  // sorted by time (offs before ons at the same moment), so quantizing to samples keeps the order
  struct Ev { double ppq; int order; uint8_t s, d1, d2; };
  Ev evs[1024]; int nev = 0;
  auto push = [&](double ppq, int order, uint8_t s, uint8_t d1, uint8_t d2) { if (nev < 1024) evs[nev++] = { ppq, order, s, d1, d2 }; };

  // note-offs due in this block
  for (size_t i = 0; i < mHeld.size();) {
    if (mHeld[i].offPpq < ppqEnd) {
      push(mHeld[i].offPpq, 0, (uint8_t)(0x80 | ((mHeld[i].channel - 1) & 15)), mHeld[i].note, 0);
      mHeld[i] = mHeld.back(); mHeld.pop_back();
    } else i++;
  }
  // new notes
  mScratch.clear();
  if (ppqEnd > ppqFrom) CollectNotes(p, ppqFrom, ppqEnd, mScratch, &mScale);
  // a ratchet's later hits can fall after this block: keep them for the block they belong to
  for (size_t i = 0; i < mPending.size();) {
    if (mPending[i].ppq < ppqEnd) { mScratch.push_back(mPending[i]); mPending[i] = mPending.back(); mPending.pop_back(); }
    else i++;
  }
  for (size_t i = 0; i < mScratch.size();) {
    if (mScratch[i].ppq >= ppqEnd) { if (mPending.size() < 512) mPending.push_back(mScratch[i]); mScratch[i] = mScratch.back(); mScratch.pop_back(); }
    else i++;
  }
  std::sort(mScratch.begin(), mScratch.end(), [](const NoteEvent& a, const NoteEvent& b) { return a.ppq < b.ppq; });
  for (const NoteEvent& e : mScratch) {
    // the same note still sounding: end it first
    for (size_t i = 0; i < mHeld.size(); i++) {
      if (mHeld[i].channel == e.channel && mHeld[i].note == e.note) {
        push(e.ppq, 0, (uint8_t)(0x80 | ((e.channel - 1) & 15)), e.note, 0);
        mHeld[i] = mHeld.back(); mHeld.pop_back(); break;
      }
    }
    push(e.ppq, 1, (uint8_t)(0x90 | ((e.channel - 1) & 15)), e.note, e.velocity);
    const double offPpq = e.ppq + e.length;
    if (offPpq < ppqEnd) push(offPpq, 0, (uint8_t)(0x80 | ((e.channel - 1) & 15)), e.note, 0);
    else if (mHeld.size() < 512) mHeld.push_back({ offPpq, e.channel, e.note });
  }
  std::stable_sort(evs, evs + nev, [](const Ev& a, const Ev& b) { return a.ppq != b.ppq ? a.ppq < b.ppq : a.order < b.order; });
  for (int i = 0; i < nev; i++) out.push_back({ offsetOf(evs[i].ppq), evs[i].s, evs[i].d1, evs[i].d2 });

  for (int t = 0; t < kTracks; t++) {
    const int64_t c = (int64_t)std::floor(ppqStart * StepsPerQuarter(p.tracks[t].division));
    mPlayhead[t] = StepForCount(p, t, CapturedCount(p, t, c));
  }
}

// ---------------------------------------------------------------- MIDI file export

static void VarLen(std::vector<uint8_t>& o, uint32_t v)
{
  uint8_t b[5]; int n = 0;
  b[n++] = v & 0x7F;
  while (v >>= 7) b[n++] = (uint8_t)(0x80 | (v & 0x7F));
  while (n) o.push_back(b[--n]);
}

std::vector<uint8_t> ExportMidi(const Pattern& p, int bars, int track, double tempo, double startPpq)
{
  constexpr int kPpq = 96;
  bars = std::clamp(bars, 1, 64);
  const double endPpq = bars * 4.0;
  startPpq = std::max(0.0, startPpq);
  std::vector<NoteEvent> notes;
  CollectNotes(p, startPpq, startPpq + endPpq, notes);
  for (NoteEvent& n : notes) n.ppq -= startPpq;
  struct E { int tick; int on; uint8_t ch, note, vel; };
  std::vector<E> ev;
  for (const NoteEvent& n : notes) {
    if (track >= 0 && n.track != track) continue;
    const int on = (int)std::lround(n.ppq * kPpq);
    const int off = std::max(on + 1, std::min((int)std::lround((n.ppq + n.length) * kPpq), (int)(endPpq * kPpq)));
    ev.push_back({ on, 1, n.channel, n.note, n.velocity });
    ev.push_back({ off, 0, n.channel, n.note, 0 });
  }
  std::stable_sort(ev.begin(), ev.end(), [](const E& a, const E& b) { return a.tick != b.tick ? a.tick < b.tick : a.on < b.on; });
  std::vector<uint8_t> trk;
  const uint32_t usPerQ = (uint32_t)std::lround(60000000.0 / (tempo > 0 ? tempo : 120.0));
  trk.insert(trk.end(), { 0x00, 0xFF, 0x51, 0x03, (uint8_t)(usPerQ >> 16), (uint8_t)(usPerQ >> 8), (uint8_t)usPerQ });
  trk.insert(trk.end(), { 0x00, 0xFF, 0x58, 0x04, 4, 2, 24, 8 });
  char name[24];
  if (track >= 0) std::snprintf(name, sizeof name, "Oddstep %c", 'A' + track); else std::snprintf(name, sizeof name, "Oddstep");
  const size_t nl = std::strlen(name);
  trk.insert(trk.end(), { 0x00, 0xFF, 0x03, (uint8_t)nl }); trk.insert(trk.end(), name, name + nl);
  int last = 0;
  for (const E& e : ev) {
    VarLen(trk, (uint32_t)(e.tick - last)); last = e.tick;
    const uint8_t ch = (uint8_t)((e.ch - 1) & 15);
    if (e.on) trk.insert(trk.end(), { (uint8_t)(0x90 | ch), e.note, e.vel });
    else trk.insert(trk.end(), { (uint8_t)(0x80 | ch), e.note, 0 });
  }
  VarLen(trk, (uint32_t)std::max(0, (int)(endPpq * kPpq) - last));
  trk.insert(trk.end(), { 0xFF, 0x2F, 0x00 });
  std::vector<uint8_t> f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, (uint8_t)(kPpq >> 8), (uint8_t)kPpq, 'M', 'T', 'r', 'k' };
  const uint32_t n = (uint32_t)trk.size();
  f.insert(f.end(), { (uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n });
  f.insert(f.end(), trk.begin(), trk.end());
  return f;
}

// ---------------------------------------------------------------- defaults

void InitPattern(Pattern& p)
{
  p = Pattern();
  // A-D drums (kick, snare, closed hat, open hat in General MIDI), E-H melodic, one MIDI channel each
  static const uint8_t notes[kTracks] = { 36, 38, 42, 46, 60, 48, 72, 60 };
  for (int t = 0; t < kTracks; t++) {
    Track& tr = p.tracks[t];
    tr = Track();
    tr.drum = t < 4;
    tr.channel = (uint8_t)(t + 1);
    tr.baseNote = notes[t];
    for (Step& s : tr.steps) s = Step();
  }
}

} // namespace odd
