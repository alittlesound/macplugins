// Meloddity - stochastic melody and rhythm engine
// SPDX-License-Identifier: MIT
#include "meloddity_engine.h"
#include <algorithm>
#include <cmath>

namespace mel {

namespace {

// Note lengths in 16ths, longest first. Variation moves along this ladder.
struct Rung { double d; bool triplet; bool is32; };
constexpr Rung kLadder[] = {
  { 16.0, false, false },        // 1/1
  { 8.0, false, false },         // 1/2
  { 16.0 / 3.0, true, false },   // 1/2 triplet
  { 4.0, false, false },         // 1/4
  { 8.0 / 3.0, true, false },    // 1/4 triplet
  { 2.0, false, false },         // 1/8
  { 4.0 / 3.0, true, false },    // 1/8 triplet
  { 1.0, false, false },         // 1/16
  { 2.0 / 3.0, true, false },    // 1/16 triplet
  { 0.5, false, true },          // 1/32
};
constexpr int kLadderN = (int)(sizeof kLadder / sizeof kLadder[0]);
constexpr int kRungOfValue[kNumValues] = { 0, 1, 3, 5, 7, 9 };

// steps of each scale, in semitones from the root
struct ScaleDef { int n; int s[7]; };
constexpr ScaleDef kScales[kNumScales] = {
  { 7, { 0, 2, 4, 5, 7, 9, 11 } },   // major
  { 7, { 0, 2, 3, 5, 7, 8, 10 } },   // natural minor
  { 7, { 0, 2, 3, 5, 7, 9, 10 } },   // dorian
  { 7, { 0, 1, 3, 5, 7, 8, 10 } },   // phrygian
  { 7, { 0, 2, 4, 6, 7, 9, 11 } },   // lydian
  { 7, { 0, 2, 4, 5, 7, 9, 10 } },   // mixolydian
  { 7, { 0, 1, 3, 5, 6, 8, 10 } },   // locrian
  { 7, { 0, 2, 3, 5, 7, 8, 11 } },   // harmonic minor
  { 7, { 0, 2, 3, 5, 7, 9, 11 } },   // melodic minor
  { 5, { 0, 2, 4, 7, 9 } },          // major pentatonic
  { 5, { 0, 3, 5, 7, 10 } },         // minor pentatonic
};

// what each roll is for, so the dice for one thing don't move another
enum Kind : uint32_t { kRVary = 1, kRVarySteps, kRRest, kRLegato, kRVelocity, kRPitch, kRHarm, kRHarmPick };

uint64_t Mix(uint64_t x)
{
  x ^= x >> 30; x *= 0xBF58476D1CE4E5B9ull;
  x ^= x >> 27; x *= 0x94D049BB133111EBull;
  x ^= x >> 31;
  return x;
}

double Roll(uint32_t seed, uint64_t key, uint32_t kind)
{
  const uint64_t x = Mix(Mix((uint64_t)seed * 0x9E3779B97F4A7C15ull + kind) ^ (key + 0x632BE59BD9B4E019ull));
  return (double)(x >> 11) * (1.0 / 9007199254740992.0);
}

// The roll key of the k-th note of pass `pass`: the same every pass (dice mode), or new every pass (Realtime).
uint64_t KeyOf(int64_t pass, int k, bool realtime) { return (uint64_t)k + (realtime ? (uint64_t)(pass + 1) * 1000003ull : 0ull); }

int Clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

double PassQuarters(const Settings& s) { return Clamp(s.length, kMinLen, kMaxLen) / 4.0; }

} // namespace

const char* NoteValueName(int v)
{
  static const char* const k[kNumValues] = { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32" };
  return k[Clamp(v, 0, kNumValues - 1)];
}

const char* ScaleName(int s)
{
  static const char* const k[kNumScales] = { "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Locrian",
                                             "Harmonic minor", "Melodic minor", "Major pentatonic", "Minor pentatonic" };
  return k[Clamp(s, 0, kNumScales - 1)];
}

const char* ShapeName(int s)
{
  static const char* const k[kNumShapes] = { "Sine", "Triangle", "Ramp up", "Ramp down", "Square", "Random (S&H)", "Smooth random" };
  return k[Clamp(s, 0, kNumShapes - 1)];
}

const char* SyncRateName(int r)
{
  static const char* const k[kNumSyncRates] = { "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars", "16 bars" };
  return k[Clamp(r, 0, kNumSyncRates - 1)];
}

const char* HarmName(int h)
{
  static const char* const k[kNumHarm] = { "3rd", "4th", "5th", "6th", "Octave" };
  return k[Clamp(h, 0, kNumHarm - 1)];
}

double SyncRateQuarters(int r)
{
  static const double k[kNumSyncRates] = { 0.25, 0.5, 1, 2, 4, 8, 16, 32, 64 };
  return k[Clamp(r, 0, kNumSyncRates - 1)];
}

bool InScale(int scale, int semitone)
{
  const ScaleDef& sc = kScales[Clamp(scale, 0, kNumScales - 1)];
  semitone = ((semitone % 12) + 12) % 12;
  for (int i = 0; i < sc.n; i++) if (sc.s[i] == semitone) return true;
  return false;
}

// ---------------------------------------------------------------- LFOs

double LfoValue(const Lfo& l, int index, uint32_t seed, double ppq, double tempo)
{
  if (tempo <= 0) tempo = 120.0;
  double cycles = l.sync ? ppq / SyncRateQuarters(l.syncRate) : ppq * 60.0 / tempo * std::clamp((double)l.hz, 0.001, 50.0);
  cycles += Clamp(l.phase, 0, 359) / 360.0;
  const double c = std::floor(cycles), p = cycles - c;
  const uint32_t lseed = seed ^ (uint32_t)(index * 0x27D4EB2Du);
  switch (l.shape) {
  case kSine: return std::sin(p * 2.0 * M_PI);
  case kTriangle: return p < 0.25 ? p * 4.0 : (p < 0.75 ? 2.0 - p * 4.0 : p * 4.0 - 4.0);
  case kRampUp: return p * 2.0 - 1.0;
  case kRampDown: return 1.0 - p * 2.0;
  case kSquare: return p < 0.5 ? 1.0 : -1.0;
  case kSampleHold: return Roll(lseed, (uint64_t)(int64_t)c, 99) * 2.0 - 1.0;
  case kSmoothRandom: {
    const double a = Roll(lseed, (uint64_t)(int64_t)c, 99) * 2.0 - 1.0, b = Roll(lseed, (uint64_t)((int64_t)c + 1), 99) * 2.0 - 1.0;
    const double w = 0.5 - 0.5 * std::cos(p * M_PI);
    return a + (b - a) * w;
  }
  }
  return 0.0;
}

void Modulated(const Settings& s, double ppq, double tempo, double out[4])
{
  out[0] = s.noteValue;
  out[1] = s.variation;
  out[2] = s.legato;
  out[3] = s.rest;
  for (int i = 0; i < kNumLfos; i++) {
    const Lfo& l = s.lfo[i];
    if (!l.on || l.amount == 0) continue;
    const double v = LfoValue(l, i, s.lfoSeed, ppq, tempo) * Clamp(l.amount, -100, 100) / 100.0;
    switch (i) {
    case kTNoteValue: out[0] += v * (kNumValues - 1) * 0.5; break;   // full amount: half the knob's travel either way
    case kTVariation: out[1] += v * 100.0; break;
    case kTLegato: out[2] += v * 100.0; break;
    case kTRest: out[3] += v * 100.0; break;
    }
  }
  out[0] = std::clamp(out[0], 0.0, (double)(kNumValues - 1));
  out[1] = std::clamp(out[1], -100.0, 100.0);
  out[2] = std::clamp(out[2], 0.0, 100.0);
  out[3] = std::clamp(out[3], 0.0, 100.0);
}

// ---------------------------------------------------------------- one pass of the pattern

static int PickPitch(const Settings& s, double r)
{
  int lo = s.low, hi = s.high;
  if (lo > hi) std::swap(lo, hi);
  lo = Clamp(lo, 0, 127); hi = Clamp(hi, 0, 127);
  int total = 0;
  for (int n = lo; n <= hi; n++) total += s.prob[((n - s.key) % 12 + 12) % 12];
  if (total <= 0) return -1;
  double x = r * total;
  for (int n = lo; n <= hi; n++) {
    x -= s.prob[((n - s.key) % 12 + 12) % 12];
    if (x < 0) return n;
  }
  for (int n = hi; n >= lo; n--) if (s.prob[((n - s.key) % 12 + 12) % 12] > 0) return n;
  return -1;
}

static int Harmonize(const Settings& s, int note, int which)
{
  if (which == kHOct) return note + 12 <= 127 ? note + 12 : -1;
  static const int kDegrees[kNumHarm] = { 2, 3, 4, 5, 7 };
  const ScaleDef& sc = kScales[Clamp(s.scale, 0, kNumScales - 1)];
  const int rel = ((note - s.key) % 12 + 12) % 12;
  int d = 0;
  for (int i = 0; i < sc.n; i++) if (sc.s[i] <= rel) d = i;
  const int off = rel - sc.s[d];   // a note outside the scale keeps its distance from the degree below it
  const int t = d + kDegrees[which];
  const int h = note - rel + sc.s[t % sc.n] + 12 * (t / sc.n) + off;
  return h <= 127 ? h : -1;
}

void WalkPass(const Settings& s, int64_t pass, double tempo, std::vector<Step>& out)
{
  out.clear();
  const double len = Clamp(s.length, kMinLen, kMaxLen);
  const double start = pass * len / 4.0;
  double t = 0;
  for (int k = 0; t < len - 1e-9 && k < 512; k++) {
    double m[4];
    Modulated(s, start + t / 4.0, tempo, m);
    const uint64_t rk = KeyOf(pass, k, s.rhyRealtime != 0), mk = KeyOf(pass, k, s.melRealtime != 0);
    // length: the note value, maybe varied along the ladder (left: longer, right: shorter)
    const int baseRung = kRungOfValue[Clamp((int)std::lround(m[0]), 0, kNumValues - 1)];
    int rung = baseRung;
    if (std::fabs(m[1]) > 0 && Roll(s.rhySeed, rk, kRVary) * 100.0 < std::fabs(m[1])) {
      int cand[kLadderN], nc = 0;
      const int dir = m[1] < 0 ? -1 : 1;
      for (int i = baseRung + dir; i >= 0 && i < kLadderN; i += dir) {
        if (kLadder[i].triplet && !s.triplets) continue;
        if (kLadder[i].is32 && !s.allow32) continue;
        cand[nc++] = i;
      }
      if (nc > 0) {
        const double r = Roll(s.rhySeed, rk, kRVarySteps);
        const int steps = r < 0.6 ? 1 : (r < 0.9 ? 2 : 3);
        rung = cand[std::min(steps, nc) - 1];
      }
    }
    Step st;
    st.t = t;
    st.dur = std::min(kLadder[rung].d, len - t);
    const bool rest = Roll(s.rhySeed, rk, kRRest) * 100.0 < m[3];
    st.legato = Roll(s.rhySeed, rk, kRLegato) * 100.0 < m[2];
    st.pitch = rest ? -1 : PickPitch(s, Roll(s.melSeed, mk, kRPitch));
    const double vr = Roll(s.rhySeed, rk, kRVelocity) * 2.0 - 1.0;
    st.velocity = (uint8_t)Clamp(s.velocity + (int)std::lround(vr * Clamp(s.velVar, 0, 64)), 1, 127);
    if (st.pitch >= 0 && s.harmony > 0 && (s.harmMask & ((1 << kNumHarm) - 1)) && Roll(s.melSeed, mk, kRHarm) * 100.0 < s.harmony) {
      int opts[kNumHarm], no = 0;
      for (int h = 0; h < kNumHarm; h++) if (s.harmMask & (1 << h)) opts[no++] = h;
      const int which = opts[std::min(no - 1, (int)(Roll(s.melSeed, mk, kRHarmPick) * no))];
      st.harm = Harmonize(s, st.pitch, which);
    }
    out.push_back(st);
    t += st.dur;
  }
}

// ---------------------------------------------------------------- notes in a time range

namespace {

// This pass and the next, so a legato note at the loop point can overlap the next loop's first note.
// The step lists are kept per thread and reused, so the audio thread doesn't allocate once they have grown.
struct Window {
  const Settings& s; double tempo;
  int64_t base = 0;                 // pass held in v[1]
  std::vector<Step>* v;
  Window(const Settings& set, double t) : s(set), tempo(t) {
    static thread_local std::vector<Step> bufs[3];
    v = bufs;
    for (int i = 0; i < 3; i++) if (v[i].capacity() < 160) v[i].reserve(160);
  }
  void Load(int64_t pass) {
    base = pass;
    v[0].clear();   // (ties stop at the loop point, so nothing needs the pass before)
    WalkPass(s, pass, tempo, v[1]);
    WalkPass(s, pass + 1, tempo, v[2]);
  }
  void Advance() {
    std::swap(v[0], v[1]); std::swap(v[1], v[2]);
    base++;
    WalkPass(s, base + 1, tempo, v[2]);
  }
  // the step after (slot, i), or null past the window
  const Step* Next(int& slot, int& i) const {
    if (i + 1 < (int)v[slot].size()) { i++; return &v[slot][i]; }
    while (slot < 2) { slot++; i = 0; if (!v[slot].empty()) return &v[slot][0]; }
    return nullptr;
  }
};

bool TiedFrom(const Step* prev, const Step& st) { return prev && prev->legato && prev->pitch >= 0 && st.pitch >= 0 && prev->pitch == st.pitch; }

// how long the note starting at (slot, i) lasts, in 16ths, following its ties
double NoteLength(const Window& w, int slot, int i)
{
  const Step* cur = &w.v[slot][i];
  double len = 0;
  for (int guard = 0; guard < 512; guard++) {
    if (!cur->legato) return len + cur->dur - std::min(cur->dur * 0.2, 0.5);   // a detached note: let go a little early
    int sl = slot, j = i;
    const Step* nx = w.Next(sl, j);
    if (!nx || nx->pitch < 0) return len + cur->dur;                              // legato into a rest: the full length
    if (nx->pitch != cur->pitch) return len + cur->dur + 0.1;                     // legato: overlap the next note a little
    if (sl != slot) return len + cur->dur;                                        // ties stop at the loop point: each loop starts a note
    len += cur->dur;                                                              // a tie: one longer note
    cur = nx; slot = sl; i = j;
  }
  return len + cur->dur;
}

} // namespace

void Collect(const Settings& s, double tempo, int transpose, double fromPpq, double toPpq, std::vector<NoteEvent>& out)
{
  if (toPpq <= fromPpq) return;
  const double pq = PassQuarters(s);
  const int64_t p0 = std::max<int64_t>(0, (int64_t)std::floor(fromPpq / pq));
  const int64_t p1 = (int64_t)std::floor((toPpq - 1e-12) / pq);
  if (p1 < p0) return;
  Window w(s, tempo);
  w.Load(p0);
  const uint8_t ch = (uint8_t)Clamp(s.channel, 1, 16);
  for (int64_t p = p0; p <= p1; p++) {
    if (p != p0) w.Advance();
    const double start = p * pq;
    for (int i = 0; i < (int)w.v[1].size(); i++) {
      const Step& st = w.v[1][i];
      const double on = start + st.t / 4.0;
      if (on < fromPpq || on >= toPpq || st.pitch < 0) continue;
      if (i > 0 && TiedFrom(&w.v[1][i - 1], st)) continue;   // carried on from the note before
      const double len = NoteLength(w, 1, i) / 4.0;
      const int n = st.pitch + transpose;
      if (n >= 0 && n <= 127) out.push_back({ on, len, ch, (uint8_t)n, st.velocity, false });
      if (st.harm >= 0) {
        const int h = st.harm + transpose;
        if (h >= 0 && h <= 127 && h != n) out.push_back({ on, len, ch, (uint8_t)h, (uint8_t)std::max(1, st.velocity - 8), true });
      }
    }
  }
  std::stable_sort(out.begin(), out.end(), [](const NoteEvent& a, const NoteEvent& b) { return a.ppq < b.ppq; });
}

Now NowAt(const Settings& s, double tempo, int transpose, double ppq)
{
  Now now;
  if (ppq < 0) return now;
  const double pq = PassQuarters(s);
  const int64_t p = (int64_t)std::floor(ppq / pq);
  Window w(s, tempo);
  w.Load(p);
  const double pos = (ppq - p * pq) * 4.0;
  now.step = Clamp((int)std::floor(pos) + 1, 1, Clamp(s.length, kMinLen, kMaxLen));
  for (int i = (int)w.v[1].size() - 1; i >= 0; i--) {
    const Step& st = w.v[1][i];
    if (st.t > pos + 1e-9) continue;
    if (st.pitch < 0) return now;
    now.rest = false;
    now.tied = i > 0 && TiedFrom(&w.v[1][i - 1], st);
    now.pitch = Clamp(st.pitch + transpose, 0, 127);
    // a tied note shows the harmony and velocity it started with
    int head = i;
    while (head > 0 && TiedFrom(&w.v[1][head - 1], w.v[1][head])) head--;
    const Step& h = w.v[1][head];
    now.velocity = h.velocity;
    now.harm = h.harm >= 0 ? Clamp(h.harm + transpose, 0, 127) : -1;
    return now;
  }
  return now;
}

int TransposeFor(int key, int playedNote)
{
  int d = ((playedNote % 12 - key) % 12 + 12) % 12;
  if (d > 6) d -= 12;
  return d;
}

// ---------------------------------------------------------------- player

void Player::Reset(double sampleRate)
{
  mSampleRate = sampleRate > 0 ? sampleRate : 44100.0;
  mSounding.clear(); mSounding.reserve(256);
  mScratch.clear(); mScratch.reserve(512);
  mExpected = -1.0; mWasPlaying = false;
}

void Player::AllNotesOff(std::vector<MidiOut>& out, int offset)
{
  for (const Sounding& h : mSounding) out.push_back({ offset, (uint8_t)(0x80 | ((h.channel - 1) & 15)), h.note, 0 });
  mSounding.clear();
}

void Player::Process(const Settings& s, bool playing, double ppqStart, double tempo, int transpose, int nFrames, std::vector<MidiOut>& out)
{
  if (nFrames <= 0) return;
  if (tempo <= 0) tempo = 120.0;
  if (!playing) {
    if (mWasPlaying) AllNotesOff(out, 0);
    mWasPlaying = false; mExpected = -1.0;
    return;
  }
  const double pps = tempo / 60.0 / mSampleRate;
  const double span = nFrames * pps;
  const double start = ppqStart;
  // a locate or loop is a jump; a small mismatch between blocks (host drift, rounding) is not, and the notes
  // are taken from where the last block ended so none fall into a gap or play twice
  const bool jump = !mWasPlaying || mExpected < 0 || std::fabs(start - mExpected) > std::max(2.0 * pps, 0.5 * span) + 1e-9;
  if (jump) AllNotesOff(out, 0);
  const double from = jump ? start : mExpected;
  mWasPlaying = true;
  const double end = start + span;
  mExpected = end;
  mPos = start;

  auto offsetOf = [&](double ppq) { return std::clamp((int)std::floor((ppq - start) / pps), 0, nFrames - 1); };
  struct Ev { double ppq; int order; uint8_t st, d1, d2; };
  Ev evs[1024]; int nev = 0;
  auto push = [&](double ppq, int order, uint8_t st, uint8_t d1, uint8_t d2) { if (nev < 1024) evs[nev++] = { ppq, order, st, d1, d2 }; };

  for (size_t i = 0; i < mSounding.size();) {
    if (mSounding[i].offPpq < end) { push(mSounding[i].offPpq, 0, (uint8_t)(0x80 | ((mSounding[i].channel - 1) & 15)), mSounding[i].note, 0); mSounding[i] = mSounding.back(); mSounding.pop_back(); }
    else i++;
  }
  mScratch.clear();
  if (end > from) Collect(s, tempo, transpose, from, end, mScratch);
  for (const NoteEvent& e : mScratch) {
    for (size_t i = 0; i < mSounding.size(); i++)
      if (mSounding[i].channel == e.channel && mSounding[i].note == e.note) {   // the same note again: end the old one first
        push(e.ppq, 0, (uint8_t)(0x80 | ((e.channel - 1) & 15)), e.note, 0);
        mSounding[i] = mSounding.back(); mSounding.pop_back(); break;
      }
    push(e.ppq, 1, (uint8_t)(0x90 | ((e.channel - 1) & 15)), e.note, e.velocity);
    const double off = e.ppq + e.length;
    if (off < end) push(off, 0, (uint8_t)(0x80 | ((e.channel - 1) & 15)), e.note, 0);
    else if (mSounding.size() < 512) mSounding.push_back({ off, e.channel, e.note });
  }
  std::stable_sort(evs, evs + nev, [](const Ev& a, const Ev& b) { return a.ppq != b.ppq ? a.ppq < b.ppq : a.order < b.order; });
  for (int i = 0; i < nev; i++) out.push_back({ offsetOf(evs[i].ppq), evs[i].st, evs[i].d1, evs[i].d2 });
}

// ---------------------------------------------------------------- MIDI file

static void VarLen(std::vector<uint8_t>& o, uint32_t v)
{
  uint8_t b[5]; int n = 0;
  b[n++] = v & 0x7F;
  while (v >>= 7) b[n++] = (uint8_t)(0x80 | (v & 0x7F));
  while (n) o.push_back(b[--n]);
}

std::vector<uint8_t> ExportMidi(const Settings& s, int bars, double tempo, int transpose)
{
  constexpr int kPpq = 96;
  bars = Clamp(bars, 1, 64);
  const double len = bars * 4.0;
  std::vector<NoteEvent> notes;
  Collect(s, tempo, transpose, 0.0, len, notes);
  struct E { int tick; int on; uint8_t ch, note, vel; };
  std::vector<E> ev;
  for (const NoteEvent& e : notes) {
    const int on = (int)std::lround(e.ppq * kPpq);
    const int off = std::max(on + 1, std::min((int)std::lround((e.ppq + e.length) * kPpq), (int)(len * kPpq)));
    ev.push_back({ on, 1, e.channel, e.note, e.velocity });
    ev.push_back({ off, 0, e.channel, e.note, 0 });
  }
  // offs before ons at the same tick, so a repeated note is ended before it starts again
  std::stable_sort(ev.begin(), ev.end(), [](const E& a, const E& b) { return a.tick != b.tick ? a.tick < b.tick : a.on < b.on; });
  // A harmony note can be the same as the next melody note while it still sounds: then the old one is ended
  // where the new one starts, and only the last of the offs is written.
  std::vector<uint8_t> trk;
  const uint32_t us = (uint32_t)std::lround(60000000.0 / (tempo > 0 ? tempo : 120.0));
  trk.insert(trk.end(), { 0x00, 0xFF, 0x51, 0x03, (uint8_t)(us >> 16), (uint8_t)(us >> 8), (uint8_t)us });
  trk.insert(trk.end(), { 0x00, 0xFF, 0x58, 0x04, 4, 2, 24, 8 });
  const char* name = "Meloddity";
  trk.insert(trk.end(), { 0x00, 0xFF, 0x03, 9 }); trk.insert(trk.end(), name, name + 9);
  int last = 0;
  int depth[16][128] = {};
  for (const E& e : ev) {
    const uint8_t c = (uint8_t)((e.ch - 1) & 15);
    if (!e.on) { if (depth[c][e.note] <= 0) continue; if (--depth[c][e.note] > 0) continue; }
    else if (depth[c][e.note]++ > 0) {   // still sounding: end it first
      VarLen(trk, (uint32_t)(e.tick - last)); last = e.tick;
      trk.insert(trk.end(), { (uint8_t)(0x80 | c), e.note, 0 });
    }
    VarLen(trk, (uint32_t)(e.tick - last)); last = e.tick;
    if (e.on) trk.insert(trk.end(), { (uint8_t)(0x90 | c), e.note, e.vel });
    else trk.insert(trk.end(), { (uint8_t)(0x80 | c), e.note, 0 });
  }
  VarLen(trk, (uint32_t)std::max(0, (int)(len * kPpq) - last));
  trk.insert(trk.end(), { 0xFF, 0x2F, 0x00 });
  std::vector<uint8_t> f = { 'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, (uint8_t)(kPpq >> 8), (uint8_t)kPpq, 'M', 'T', 'r', 'k' };
  const uint32_t sz = (uint32_t)trk.size();
  f.insert(f.end(), { (uint8_t)(sz >> 24), (uint8_t)(sz >> 16), (uint8_t)(sz >> 8), (uint8_t)sz });
  f.insert(f.end(), trk.begin(), trk.end());
  return f;
}

} // namespace mel
