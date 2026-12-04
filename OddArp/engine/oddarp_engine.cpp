// OddArp - probability arpeggiator engine
// SPDX-License-Identifier: MIT
#include "oddarp_engine.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace oarp {

double StepsPerQuarter(int rate)
{
  static const double k[kNumRates] = { 1.0, 1.5, 4.0 / 3.0, 2.0, 3.0, 8.0 / 3.0, 4.0, 6.0, 8.0 };
  return k[std::clamp(rate, 0, kNumRates - 1)];
}

const char* ModeName(int mode)
{
  static const char* const k[kNumModes] = { "Up", "Down", "Up/Down", "Down/Up", "Converge", "Diverge", "As played", "Random", "Chord", "Pinky up" };
  return k[std::clamp(mode, 0, kNumModes - 1)];
}

const char* RateName(int rate)
{
  static const char* const k[kNumRates] = { "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16.", "1/16", "1/16T", "1/32" };
  return k[std::clamp(rate, 0, kNumRates - 1)];
}

// ---------------------------------------------------------------- dice

static uint64_t Mix(uint64_t x)
{
  x += 0x9E3779B97F4A7C15ull;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
  return x ^ (x >> 31);
}
static double Roll(uint32_t seed, int64_t key, int what)
{
  const uint64_t h = Mix(Mix(Mix((uint64_t)seed * 0x100000001B3ull + 0x51ED) ^ (uint64_t)key) + (uint64_t)what);
  return (double)(h >> 11) * (1.0 / 9007199254740992.0);
}
enum { kRNote = 1, kRJump, kRJumpAmt, kRRatchet, kRRepeats, kRType, kRGate, kRGateAmt, kRVel, kRRandom, kRSlip };

// ---------------------------------------------------------------- the sequence

int Sequence(const Settings& s, const Held* held, int n, int* out, int* chordSize)
{
  // fixed-size buffers: this runs on the audio thread
  if (chordSize) *chordSize = 1;
  n = std::min(n, kMaxHeld);
  if (n <= 0) return 0;
  Held played[kMaxHeld];
  std::copy(held, held + n, played);
  std::sort(played, played + n, [](const Held& a, const Held& b) { return a.order < b.order; });
  int offsets[4], no = 0;
  const int oct = std::clamp<int>(s.octaves, 1, 4);
  for (int o = 0; o < oct; o++) {
    switch (s.octaveOrder) {
    case kOctDown: offsets[no++] = -12 * o; break;
    case kOctBoth: offsets[no++] = o == 0 ? 0 : ((o & 1) ? 12 * ((o + 1) / 2) : -12 * (o / 2)); break;
    default: offsets[no++] = 12 * o; break;
    }
  }
  int all[kMaxHeld * 4], m = 0;
  for (int k = 0; k < no; k++) for (int i = 0; i < n; i++) all[m++] = std::clamp(played[i].note + offsets[k], 0, 127);
  if (s.mode != kAsPlayed) {
    std::sort(all, all + m);
    m = (int)(std::unique(all, all + m) - all);
  }
  int len = 0;
  auto put = [&](int v) { if (len < kMaxSeq) out[len++] = v; };
  switch (s.mode) {
  case kDown: for (int i = m - 1; i >= 0; i--) put(all[i]); break;
  case kUpDown: for (int i = 0; i < m; i++) put(all[i]); for (int i = m - 2; i >= 1; i--) put(all[i]); break;
  case kDownUp: for (int i = m - 1; i >= 0; i--) put(all[i]); for (int i = 1; i <= m - 2; i++) put(all[i]); break;
  case kConverge: for (int lo = 0, hi = m - 1; lo <= hi; lo++, hi--) { put(all[lo]); if (hi != lo) put(all[hi]); } break;
  case kDiverge: {
    int c[kMaxHeld * 4], nc = 0;
    for (int lo = 0, hi = m - 1; lo <= hi; lo++, hi--) { c[nc++] = all[lo]; if (hi != lo) c[nc++] = all[hi]; }
    for (int i = nc - 1; i >= 0; i--) put(c[i]);
    break;
  }
  case kPinky:
    if (m == 1) put(all[0]);
    else for (int i = 0; i < m - 1; i++) { put(all[i]); put(all[m - 1]); }
    break;
  case kChord: {
    int base[kMaxHeld], nb = 0;
    for (int i = 0; i < n; i++) base[nb++] = played[i].note;
    std::sort(base, base + nb);
    nb = (int)(std::unique(base, base + nb) - base);
    for (int k = 0; k < no; k++) for (int i = 0; i < nb; i++) put(std::clamp(base[i] + offsets[k], 0, 127));
    if (chordSize) *chordSize = nb;
    break;
  }
  default: for (int i = 0; i < m; i++) put(all[i]); break;   // Up, As played, Random (picks from these)
  }
  return len;
}

// ---------------------------------------------------------------- notes

static int64_t Captured(const Settings& s, int64_t tick, double spq)
{
  if (!s.capture) return tick;
  const int64_t n = std::clamp<int>(s.captureLen, 2, 64);
  const int64_t anchor = (int64_t)std::floor(s.captureAt * spq + 1e-9);
  if (tick < anchor) return tick;
  const int64_t pos = (tick - anchor) % n;
  int64_t m = anchor - n + pos;
  if (m < 0) m = pos;
  if (s.slip > 0 && tick >= anchor + n && Roll(s.seed, tick, kRSlip) * 100.0 < s.slip) return tick;
  return m;
}

void CollectArp(const Settings& s, const Held* held, int n, int64_t startTick, double fromPpq, double toPpq, std::vector<NoteEvent>& out)
{
  if (n <= 0 || toPpq <= fromPpq) return;
  int chord = 1;
  int seq[kMaxSeq];
  const int seqLen = Sequence(s, held, n, seq, &chord);
  if (seqLen <= 0) return;
  const int entries = s.mode == kChord ? seqLen / std::max(1, chord) : seqLen;
  const double spq = StepsPerQuarter(s.rate), tickLen = 1.0 / spq;
  const double swingDelay = (std::clamp<int>(s.swing, 50, 75) - 50) / 50.0;
  const int laneSteps = std::clamp<int>(s.laneSteps, 1, kLaneSteps);
  const bool useKnobs = s.source != kLanes, useLanes = s.source != kKnobs;
  auto laneOn = [&](int lane) { return useLanes && !((s.laneMute >> lane) & 1); };
  // a chance: knob times lane. A muted lane takes its chance away: muted note chance means every note plays;
  // the other muted lanes count as 100% with the knobs, and switch their effect off on their own (Lanes only)
  auto chance = [&](int knob, int laneVal, int lane) {
    const double k = useKnobs ? knob / 100.0 : 1.0;
    double l = 1.0;
    if (useLanes) l = laneOn(lane) ? laneVal / 100.0 : ((useKnobs || lane == kLNote) ? 1.0 : 0.0);
    return k * l * 100.0;
  };
  // played velocity and channel: of the most recent key (the arp plays one stream)
  const Held* last = &held[0];
  for (int i = 1; i < n; i++) if (held[i].order > last->order) last = &held[i];

  const int64_t c0 = std::max<int64_t>(startTick, (int64_t)std::floor(fromPpq * spq) - 2);
  const int64_t c1 = (int64_t)std::ceil(toPpq * spq) + 1;
  for (int64_t c = c0; c <= c1; c++) {
    const double on = (c + ((c & 1) ? swingDelay : 0.0)) * tickLen;
    if (on < fromPpq || on >= toPpq) continue;
    const int64_t m = std::max(startTick, Captured(s, c, spq));
    const int64_t idx = m - startTick;
    const LaneStep& L = s.lanes[(int)(((m % laneSteps) + laneSteps) % laneSteps)];
    const int64_t key = s.seedLocked ? m % ((int64_t)laneSteps * std::max(1, entries)) : m;

    if (Roll(s.seed, key, kRNote) * 100.0 >= chance(s.noteChance, L.note, kLNote)) continue;

    // which note(s)
    int notes[kMaxHeld], nn = 0;
    if (s.mode == kChord) {
      const int e = (int)(idx % entries);
      for (int k = 0; k < chord && nn < kMaxHeld; k++) notes[nn++] = seq[e * chord + k];
    } else if (s.mode == kRandom) {
      notes[nn++] = seq[std::min(seqLen - 1, (int)(Roll(s.seed, key, kRRandom) * seqLen))];
    } else {
      notes[nn++] = seq[(int)(idx % seqLen)];
    }

    // octaves: the lane's fixed shift, then a chance to jump
    int shift = laneOn(kLOctave) ? 12 * std::clamp<int>(L.octave, -2, 2) : 0;
    bool jumped = false;
    const int jlo = std::clamp<int>(s.jumpMin, -3, 3), jhi = std::clamp<int>(s.jumpMax, -3, 3);
    if ((jlo != 0 || jhi != 0) && jhi >= jlo && Roll(s.seed, key, kRJump) * 100.0 < chance(s.jumpChance, L.jump, kLJump)) {
      int choices[7], nc = 0;
      for (int j = jlo; j <= jhi; j++) if (j != 0) choices[nc++] = j;
      if (nc > 0) {
        shift += 12 * choices[std::min(nc - 1, (int)(Roll(s.seed, key, kRJumpAmt) * nc))];
        jumped = true;
      }
    }

    // gate
    double gate = laneOn(kLGate) ? L.gate : s.gate;
    if (Roll(s.seed, key, kRGate) * 100.0 < chance(s.gateChance, L.gateChance, kLGateChance)) {
      const int lo = std::min(s.gateMin, s.gateMax), hi = std::max(s.gateMin, s.gateMax);
      gate = lo + Roll(s.seed, key, kRGateAmt) * (hi - lo);
    }
    gate = std::clamp(gate, 5.0, 100.0);

    // ratchets: a count from the range, rolled for each note
    int hits = 1;
    if (Roll(s.seed, key, kRRatchet) * 100.0 < chance(s.ratchetChance, L.ratchet, kLRatchet)) {
      int lo = s.repMin, hi = s.repMax;
      if (laneOn(kLRepeats)) { lo = L.repMin; hi = L.repMax; }
      lo = std::clamp(lo, 2, 8); hi = std::clamp(hi, 2, 8);
      if (hi < lo) std::swap(lo, hi);
      hits = lo + std::min(hi - lo, (int)(Roll(s.seed, key, kRRepeats) * (hi - lo + 1)));
    }
    int type = s.ratchetType;
    if (type == kAny) type = std::min(2, (int)(Roll(s.seed, key, kRType) * 3));

    // velocity
    int vel = s.fixedVelocity ? s.fixedVelocity : last->velocity;
    if (laneOn(kLVelocity)) vel = (int)std::lround(vel * L.velocity / 100.0);
    if (s.velocityVar) vel += (int)std::lround((Roll(s.seed, key, kRVel) * 2.0 - 1.0) * s.velocityVar);
    vel = std::clamp(vel, 1, 127);
    const uint8_t ch = s.channel ? s.channel : last->channel;

    const double noteLen = tickLen * gate / 100.0;
    for (int k = 0; k < nn; k++) {
      const int note = std::clamp(notes[k] + shift, 0, 127);
      if (hits == 1) { out.push_back({ on, noteLen, ch, (uint8_t)note, (uint8_t)vel, jumped }); continue; }
      auto shape = [&](double x) { return type == kAccel ? std::sqrt(x) : (type == kDecel ? x * x : x); };
      for (int h = 0; h < hits; h++) {
        const double a = shape((double)h / hits) * tickLen, b = shape((double)(h + 1) / hits) * tickLen;
        out.push_back({ on + a, std::max(tickLen * 0.02, std::min(noteLen, (b - a) * 0.8)), ch, (uint8_t)note, (uint8_t)vel, jumped });
      }
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const NoteEvent& a, const NoteEvent& b) { return a.ppq < b.ppq; });
}

// ---------------------------------------------------------------- player

void Player::Reset(double sampleRate)
{
  mSampleRate = sampleRate > 0 ? sampleRate : 44100.0;
  mSounding.clear(); mSounding.reserve(256);
  mScratch.reserve(512); mPending.clear(); mPending.reserve(512);
  mExpected = -1.0; mWasPlaying = false; mNeedStart = true; mLaneStep = -1;
}

void Player::NoteOn(uint8_t channel, uint8_t note, uint8_t velocity, double)
{
  // with Hold: a key pressed while no key is down starts a new chord
  if (mNumKeys == 0) mNumLatched = 0;
  for (int i = 0; i < mNumKeys; i++) if (mKeys[i].note == note) return;
  if (mNumKeys < kMaxHeld) mKeys[mNumKeys++] = { note, velocity, channel, ++mOrder };
  bool have = false;
  for (int i = 0; i < mNumLatched; i++) if (mLatched[i].note == note) have = true;
  if (!have && mNumLatched < kMaxHeld) mLatched[mNumLatched++] = { note, velocity, channel, mOrder };
}

void Player::NoteOff(uint8_t, uint8_t note)
{
  for (int i = 0; i < mNumKeys; i++)
    if (mKeys[i].note == note) { mKeys[i] = mKeys[--mNumKeys]; break; }
}

int Player::Held(oarp::Held* out, int max) const
{
  // the latched set is the keys down plus, with Hold, the ones let go since
  const int n = std::min(max, mNumLatched);
  for (int i = 0; i < n; i++) out[i] = mLatched[i];
  return n;
}

void Player::AllNotesOff(std::vector<MidiOut>& out, int offset)
{
  for (const Sounding& h : mSounding) out.push_back({ offset, (uint8_t)(0x80 | ((h.channel - 1) & 15)), h.note, 0 });
  mSounding.clear();
}

void Player::Process(const Settings& s, bool playing, double ppqStart, double tempo, int nFrames, std::vector<MidiOut>& out)
{
  if (nFrames <= 0) return;
  if (tempo <= 0) tempo = 120.0;
  const double pps = tempo / 60.0 / mSampleRate;
  // the host's position while it plays; our own clock while it is stopped
  const double span = nFrames * pps;
  double start, from;
  if (playing) {
    start = ppqStart;
    // a locate or loop is a jump; a small mismatch between blocks (host drift, rounding) is not, and the
    // notes are taken from where the last block ended so none fall into a gap or play twice
    const bool jump = !mWasPlaying || mExpected < 0 || std::fabs(start - mExpected) > std::max(2.0 * pps, 0.5 * span) + 1e-9;
    if (jump) {
      AllNotesOff(out, 0);
      mPending.clear();
      // the arp keeps its place in the groove through hiccups and forward jumps; it starts again only when
      // the transport starts or jumps back (a loop or a locate)
      if (!mWasPlaying || mExpected < 0 || start < mExpected - 0.5) mNeedStart = true;
    }
    from = jump ? start : mExpected;
  } else {
    if (mWasPlaying) { AllNotesOff(out, 0); mPending.clear(); mNeedStart = true; }
    start = from = mFree;
  }
  mWasPlaying = playing;
  const double end = start + span;
  mExpected = end;
  mFree = end;
  mPos = start;

  // without Hold, the arp plays the keys that are down
  if (!s.hold) {
    mNumLatched = 0;
    for (int i = 0; i < mNumKeys; i++) mLatched[mNumLatched++] = mKeys[i];
  } else if (!mHoldWasOn) {
    mNumLatched = 0;
    for (int i = 0; i < mNumKeys; i++) mLatched[mNumLatched++] = mKeys[i];
  }
  mHoldWasOn = s.hold != 0;

  const double spq = StepsPerQuarter(s.rate);
  if (mNumLatched == 0) { mNeedStart = true; mLaneStep = -1; }
  else if (mNeedStart) {
    // a new chord starts on the next tick (or keeps its place in the song without Retrigger)
    mStartTick = s.retrigger ? (int64_t)std::ceil(from * spq - 1e-9) : 0;
    mNeedStart = false;
  }

  auto offsetOf = [&](double ppq) { return std::clamp((int)std::floor((ppq - start) / pps), 0, nFrames - 1); };
  struct Ev { double ppq; int order; uint8_t s, d1, d2; };
  Ev evs[1024]; int nev = 0;
  auto push = [&](double ppq, int order, uint8_t st, uint8_t d1, uint8_t d2) { if (nev < 1024) evs[nev++] = { ppq, order, st, d1, d2 }; };

  for (size_t i = 0; i < mSounding.size();) {
    if (mSounding[i].offPpq < end) { push(mSounding[i].offPpq, 0, (uint8_t)(0x80 | ((mSounding[i].channel - 1) & 15)), mSounding[i].note, 0); mSounding[i] = mSounding.back(); mSounding.pop_back(); }
    else i++;
  }
  mScratch.clear();
  if (mNumLatched > 0 && end > from) CollectArp(s, mLatched, mNumLatched, mStartTick, from, end, mScratch);
  // a ratchet's later hits can fall after this block: keep them for the block they belong to
  for (size_t i = 0; i < mPending.size();) {
    if (mPending[i].ppq < end) { mScratch.push_back(mPending[i]); mPending[i] = mPending.back(); mPending.pop_back(); }
    else i++;
  }
  for (size_t i = 0; i < mScratch.size();) {
    if (mScratch[i].ppq >= end) { if (mPending.size() < 512) mPending.push_back(mScratch[i]); mScratch[i] = mScratch.back(); mScratch.pop_back(); }
    else i++;
  }
  std::sort(mScratch.begin(), mScratch.end(), [](const NoteEvent& a, const NoteEvent& b) { return a.ppq < b.ppq; });
  for (const NoteEvent& e : mScratch) {
    for (size_t i = 0; i < mSounding.size(); i++)
      if (mSounding[i].channel == e.channel && mSounding[i].note == e.note) {
        push(e.ppq, 0, (uint8_t)(0x80 | ((e.channel - 1) & 15)), e.note, 0);
        mSounding[i] = mSounding.back(); mSounding.pop_back(); break;
      }
    push(e.ppq, 1, (uint8_t)(0x90 | ((e.channel - 1) & 15)), e.note, e.velocity);
    const double off = e.ppq + e.length;
    if (off < end) push(off, 0, (uint8_t)(0x80 | ((e.channel - 1) & 15)), e.note, 0);
    else if (mSounding.size() < 512) mSounding.push_back({ off, e.channel, e.note });
  }
  std::stable_sort(evs, evs + nev, [](const Ev& a, const Ev& b) { return a.ppq != b.ppq ? a.ppq < b.ppq : a.order < b.order; });
  for (int i = 0; i < nev; i++) out.push_back({ offsetOf(evs[i].ppq), evs[i].s, evs[i].d1, evs[i].d2 });

  if (mNumLatched > 0) {
    const int64_t c = std::max(mStartTick, Captured(s, (int64_t)std::floor(start * spq), spq));
    const int ls = std::clamp<int>(s.laneSteps, 1, kLaneSteps);
    mLaneStep = (int)(((c % ls) + ls) % ls);
  }
}

// ---------------------------------------------------------------- MIDI file

static void VarLen(std::vector<uint8_t>& o, uint32_t v)
{
  uint8_t b[5]; int n = 0;
  b[n++] = v & 0x7F;
  while (v >>= 7) b[n++] = (uint8_t)(0x80 | (v & 0x7F));
  while (n) o.push_back(b[--n]);
}

std::vector<uint8_t> ExportMidi(const Settings& s, const Held* held, int n, int bars, double tempo, double startPpq)
{
  constexpr int kPpq = 96;
  bars = std::clamp(bars, 1, 64);
  const double len = bars * 4.0;
  startPpq = std::max(0.0, startPpq);
  std::vector<NoteEvent> notes;
  const int64_t startTick = (int64_t)std::ceil(startPpq * StepsPerQuarter(s.rate) - 1e-9);
  CollectArp(s, held, n, startTick, startPpq, startPpq + len, notes);
  struct E { int tick; int on; uint8_t ch, note, vel; };
  std::vector<E> ev;
  for (const NoteEvent& e : notes) {
    const int on = (int)std::lround((e.ppq - startPpq) * kPpq);
    const int off = std::max(on + 1, std::min((int)std::lround((e.ppq - startPpq + e.length) * kPpq), (int)(len * kPpq)));
    ev.push_back({ on, 1, e.channel, e.note, e.velocity });
    ev.push_back({ off, 0, e.channel, e.note, 0 });
  }
  std::stable_sort(ev.begin(), ev.end(), [](const E& a, const E& b) { return a.tick != b.tick ? a.tick < b.tick : a.on < b.on; });
  std::vector<uint8_t> trk;
  const uint32_t us = (uint32_t)std::lround(60000000.0 / (tempo > 0 ? tempo : 120.0));
  trk.insert(trk.end(), { 0x00, 0xFF, 0x51, 0x03, (uint8_t)(us >> 16), (uint8_t)(us >> 8), (uint8_t)us });
  trk.insert(trk.end(), { 0x00, 0xFF, 0x58, 0x04, 4, 2, 24, 8 });
  const char* name = "OddArp";
  trk.insert(trk.end(), { 0x00, 0xFF, 0x03, 6 }); trk.insert(trk.end(), name, name + 6);
  int last = 0;
  for (const E& e : ev) {
    VarLen(trk, (uint32_t)(e.tick - last)); last = e.tick;
    const uint8_t ch = (uint8_t)((e.ch - 1) & 15);
    if (e.on) trk.insert(trk.end(), { (uint8_t)(0x90 | ch), e.note, e.vel });
    else trk.insert(trk.end(), { (uint8_t)(0x80 | ch), e.note, 0 });
  }
  VarLen(trk, (uint32_t)std::max(0, (int)(len * kPpq) - last));
  trk.insert(trk.end(), { 0xFF, 0x2F, 0x00 });
  std::vector<uint8_t> f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, (uint8_t)(kPpq >> 8), (uint8_t)kPpq, 'M', 'T', 'r', 'k' };
  const uint32_t sz = (uint32_t)trk.size();
  f.insert(f.end(), { (uint8_t)(sz >> 24), (uint8_t)(sz >> 16), (uint8_t)(sz >> 8), (uint8_t)sz });
  f.insert(f.end(), trk.begin(), trk.end());
  return f;
}

} // namespace oarp
