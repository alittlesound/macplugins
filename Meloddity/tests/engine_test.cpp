// Meloddity engine tests: dice, faders, range, rhythm knobs, ties, harmony, transpose, LFOs, playback in host
// blocks (as a DAW calls it), loops and locates, MIDI export.
// SPDX-License-Identifier: MIT
#include "meloddity_engine.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <vector>

using namespace mel;

static int gFails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); gFails++; } } while (0)

static std::vector<NoteEvent> Notes(const Settings& s, double from, double to, int tr = 0, double tempo = 120)
{
  std::vector<NoteEvent> v;
  Collect(s, tempo, tr, from, to, v);
  return v;
}

static bool Same(const NoteEvent& a, const NoteEvent& b, double shift = 0)
{
  return std::fabs(a.ppq + shift - b.ppq) < 1e-9 && std::fabs(a.length - b.length) < 1e-9 && a.note == b.note && a.velocity == b.velocity && a.harmony == b.harmony;
}

// plays the pattern through the Player in blocks, like a host; returns note-on (ppq, note) and checks offs balance
struct Played { std::vector<std::pair<double, int>> ons; int offs = 0; int maxSounding = 0; };
static Played Play(const Settings& s, double seconds, int block, double tempo = 120, double sr = 44100, int transpose = 0)
{
  Player p; p.Reset(sr);
  Played r;
  std::vector<MidiOut> out;
  std::set<int> sounding;
  const double pps = tempo / 60.0 / sr;
  double ppq = 0;
  for (int done = 0; done < (int)(seconds * sr); done += block) {
    out.clear();
    p.Process(s, true, ppq, tempo, transpose, block, out);
    int lastOff = -1;
    for (const MidiOut& m : out) {
      CHECK(m.offset >= 0 && m.offset < block);
      CHECK(m.offset >= lastOff); lastOff = m.offset;
      if ((m.status & 0xF0) == 0x90) { r.ons.push_back({ ppq + m.offset * pps, m.data1 }); CHECK(!sounding.count(m.data1)); sounding.insert(m.data1); }
      else if ((m.status & 0xF0) == 0x80) { r.offs++; sounding.erase(m.data1); }
    }
    r.maxSounding = std::max(r.maxSounding, (int)sounding.size());
    ppq += block * pps;
  }
  out.clear();
  p.Process(s, false, ppq, tempo, transpose, block, out);   // transport stops: everything ends
  for (const MidiOut& m : out) if ((m.status & 0xF0) == 0x80) { r.offs++; sounding.erase(m.data1); }
  CHECK(sounding.empty());
  return r;
}

int main()
{
  Settings base;

  // ---- dice mode: the same pattern every loop (no LFOs)
  {
    Settings s = base; s.length = 16; s.variation = 40; s.legato = 30; s.rest = 20; s.harmony = 40;
    const auto a = Notes(s, 0, 4), b = Notes(s, 4, 8);
    CHECK(!a.empty());
    CHECK(a.size() == b.size());
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) CHECK(Same(a[i], b[i], 4.0));
    // a new melody roll changes the pitches but not the rhythm
    Settings m = s; m.melSeed ^= 0x1234567;
    const auto c = Notes(m, 0, 4);
    int pitchDiff = 0; std::set<double> onA, onC;
    for (auto& e : a) if (!e.harmony) onA.insert(e.ppq);
    for (auto& e : c) if (!e.harmony) onC.insert(e.ppq);
    for (size_t i = 0; i < std::min(a.size(), c.size()); i++) if (a[i].note != c[i].note) pitchDiff++;
    CHECK(pitchDiff > 0);
    // (ties depend on pitch, so the note-ons can merge differently; the steps themselves don't move)
    std::vector<Step> sa, sc; WalkPass(s, 0, 120, sa); WalkPass(m, 0, 120, sc);
    CHECK(sa.size() == sc.size());
    for (size_t i = 0; i < std::min(sa.size(), sc.size()); i++) { CHECK(sa[i].t == sc[i].t); CHECK(sa[i].dur == sc[i].dur); }
    // a new rhythm roll moves the steps
    Settings r = s; r.rhySeed ^= 0x7654321;
    std::vector<Step> sr; WalkPass(r, 0, 120, sr);
    bool differ = sr.size() != sa.size();
    for (size_t i = 0; !differ && i < sa.size(); i++) differ = sa[i].dur != sr[i].dur || (sa[i].pitch < 0) != (sr[i].pitch < 0);
    CHECK(differ);
  }

  // ---- Realtime: every loop rolls fresh numbers
  {
    Settings s = base; s.melRealtime = 1; s.rest = 0; s.legato = 0;
    const auto a = Notes(s, 0, 4), b = Notes(s, 4, 8);
    int diff = 0;
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) if (a[i].note != b[i].note) diff++;
    CHECK(diff > 0);
  }

  // ---- faders and range
  {
    Settings s = base; std::memset(s.prob, 0, 12); s.prob[7] = 50;   // only the 5th (G in C)
    s.low = 40; s.high = 80; s.rest = 0;
    const auto v = Notes(s, 0, 16);
    CHECK(!v.empty());
    for (auto& e : v) { CHECK(e.note % 12 == 7); CHECK(e.note >= 40 && e.note <= 80); }
    // the faders count from the key: key D, the same fader is A
    s.key = 2;
    for (auto& e : Notes(s, 0, 16)) CHECK(e.note % 12 == 9);
    // all faders down: nothing plays
    std::memset(s.prob, 0, 12);
    CHECK(Notes(s, 0, 16).empty());
    // a one-note range
    Settings t = base; t.low = t.high = 60; t.rest = 0; t.legato = 0;
    for (auto& e : Notes(t, 0, 8)) CHECK(e.note == 60);
    // Low above High works the same as swapped
    Settings u = base; u.low = 72; u.high = 48; Settings w = base;
    const auto x = Notes(u, 0, 8), y = Notes(w, 0, 8);
    CHECK(x.size() == y.size());
    for (size_t i = 0; i < std::min(x.size(), y.size()); i++) CHECK(Same(x[i], y[i]));
    // every note in the range gets picked with its chance (roughly)
    Settings c = base; c.melRealtime = 1; c.rest = 0; c.legato = 0; std::memset(c.prob, 0, 12); c.prob[0] = 100; c.prob[4] = 50;
    c.low = 60; c.high = 71;
    int n0 = 0, n4 = 0;
    for (auto& e : Notes(c, 0, 400)) { if (e.note == 60) n0++; else if (e.note == 64) n4++; else CHECK(false); }
    CHECK(n0 > 0 && n4 > 0);
    const double ratio = (double)n0 / n4;
    CHECK(ratio > 1.7 && ratio < 2.3);
  }

  // ---- rhythm knobs
  {
    Settings s = base; s.rest = 0; s.legato = 0; s.variation = 0;
    s.noteValue = kV16; s.length = 16;
    CHECK(Notes(s, 0, 4).size() == 16);
    s.noteValue = kV8; CHECK(Notes(s, 0, 4).size() == 8);
    s.noteValue = kV32; CHECK(Notes(s, 0, 4).size() == 32);
    s.noteValue = kV1; CHECK(Notes(s, 0, 4).size() == 1);
    // the last note is cut at the loop point: 1/4 notes in a 6-step loop are 4 + 2
    s.noteValue = kV4; s.length = 6;
    std::vector<Step> st; WalkPass(s, 0, 120, st);
    CHECK(st.size() == 2 && st[0].dur == 4 && st[1].dur == 2);
    // Rest 100: silence; Rest 50: about half
    Settings r = base; r.rest = 100; CHECK(Notes(r, 0, 16).empty());
    r.rest = 50; r.legato = 0; r.rhyRealtime = 1;
    const size_t half = Notes(r, 0, 100).size();
    CHECK(half > 140 && half < 260);   // of 400 sixteenths
    // Variation right: only shorter notes; left: only longer; 12 o'clock: none
    Settings v = base; v.rest = 0; v.legato = 0; v.noteValue = kV8; v.rhyRealtime = 1; v.length = 64;
    v.variation = 100; v.triplets = 0; v.allow32 = 1;
    std::set<double> durs;
    for (int p = 0; p < 20; p++) { WalkPass(v, p, 120, st); for (size_t i = 0; i + 1 < st.size(); i++) durs.insert(st[i].dur); }
    for (double d : durs) CHECK(d == 1.0 || d == 0.5);   // 1/16, 1/32 (no triplets, nothing longer)
    v.allow32 = 0; durs.clear();
    for (int p = 0; p < 20; p++) { WalkPass(v, p, 120, st); for (size_t i = 0; i + 1 < st.size(); i++) durs.insert(st[i].dur); }
    for (double d : durs) CHECK(d == 1.0);
    v.triplets = 1; durs.clear();
    for (int p = 0; p < 20; p++) { WalkPass(v, p, 120, st); for (size_t i = 0; i + 1 < st.size(); i++) durs.insert(std::round(st[i].dur * 300) / 300); }
    CHECK(durs.count(std::round(4.0 / 3.0 * 300) / 300) == 1);   // 1/8 triplet
    v.variation = -100; v.triplets = 0; durs.clear();
    for (int p = 0; p < 20; p++) { WalkPass(v, p, 120, st); for (size_t i = 0; i + 1 < st.size(); i++) durs.insert(st[i].dur); }
    for (double d : durs) CHECK(d == 4.0 || d == 8.0 || d == 16.0);
  }

  // ---- Legato: ties make one long note, different notes overlap a little
  {
    Settings s = base; s.rest = 0; s.legato = 100; std::memset(s.prob, 0, 12); s.prob[0] = 100; s.low = s.high = 60; s.length = 16;
    auto v = Notes(s, 0, 8);
    CHECK(v.size() == 2);                       // one note per loop (ties stop at the loop point)
    if (v.size() == 2) { CHECK(std::fabs(v[0].length - 4.0) < 1e-9); CHECK(std::fabs(v[1].ppq - 4.0) < 1e-9); }
    Settings d = base; d.rest = 0; d.legato = 100; std::memset(d.prob, 0, 12); d.prob[0] = 100; d.prob[7] = 100; d.low = 60; d.high = 67;
    v = Notes(d, 0, 4);
    for (size_t i = 0; i + 1 < v.size(); i++) if (v[i].note != v[i + 1].note) CHECK(v[i].ppq + v[i].length > v[i + 1].ppq);
    Settings n = base; n.rest = 0; n.legato = 0;
    v = Notes(n, 0, 4);
    for (size_t i = 0; i + 1 < v.size(); i++) CHECK(v[i].ppq + v[i].length < v[i + 1].ppq);
  }

  // ---- harmony in the key's scale
  {
    Settings s = base; s.rest = 0; s.legato = 0; s.harmony = 100; s.harmMask = 1 << kH3rd; s.key = 0; s.scale = kMajor;
    std::memset(s.prob, 0, 12); s.prob[4] = 100; s.low = 60; s.high = 71;      // E
    auto v = Notes(s, 0, 4);
    int h = 0;
    for (auto& e : v) if (e.harmony) { h++; CHECK(e.note == 67); }             // E -> G
    CHECK(h == 16);
    std::memset(s.prob, 0, 12); s.prob[11] = 100;                              // B -> D above
    for (auto& e : Notes(s, 0, 4)) if (e.harmony) CHECK(e.note == 74);
    s.scale = kMinor; std::memset(s.prob, 0, 12); s.prob[0] = 100;             // C minor: C -> Eb
    for (auto& e : Notes(s, 0, 4)) if (e.harmony) CHECK(e.note == 63);
    s.harmMask = 1 << kHOct;
    for (auto& e : Notes(s, 0, 4)) if (e.harmony) CHECK(e.note == 72);
    s.harmony = 0;
    for (auto& e : Notes(s, 0, 4)) CHECK(!e.harmony);
  }

  // ---- transpose from a played key
  {
    CHECK(TransposeFor(0, 65) == 5);   // C -> F: up 5
    CHECK(TransposeFor(2, 65) == 3);   // D -> F: up 3
    CHECK(TransposeFor(0, 67) == -5);  // C -> G: down 5 (the nearer way)
    CHECK(TransposeFor(0, 66) == 6);
    Settings s = base;
    const auto a = Notes(s, 0, 4), b = Notes(s, 0, 4, 3);
    CHECK(a.size() == b.size());
    for (size_t i = 0; i < std::min(a.size(), b.size()); i++) CHECK(b[i].note == a[i].note + 3);
  }

  // ---- LFOs: in range, synced ones repeat with the bar, and they move the knobs
  {
    Lfo l; l.on = 1;
    for (int sh = 0; sh < kNumShapes; sh++) {
      l.shape = (uint8_t)sh;
      for (double q = 0; q < 64; q += 0.37) { const double v = LfoValue(l, 0, 7, q, 120); CHECK(v >= -1.0001 && v <= 1.0001); }
      l.sync = 1; l.syncRate = kR1Bar;
      CHECK(std::fabs(LfoValue(l, 0, 7, 1.3, 120) - LfoValue(l, 0, 7, 5.3, 120)) < 1e-9 || sh >= kSampleHold);
    }
    l.shape = kRampUp; l.sync = 0; l.hz = 1.0f;          // free: 1 Hz at 120 BPM = 2 quarters per cycle
    CHECK(std::fabs(LfoValue(l, 0, 7, 0.5, 120) - LfoValue(l, 0, 7, 2.5, 120)) < 1e-9);
    Settings s = base; s.rest = 0; s.lfo[kTRest].on = 1; s.lfo[kTRest].amount = 100; s.lfo[kTRest].shape = kSquare;
    s.lfo[kTRest].syncRate = kR2Bars; s.rhyRealtime = 1; s.legato = 0;
    // first bar of each cycle: rest up to 100 (silence); second bar: down (all notes)
    CHECK(Notes(s, 0, 4).empty());
    CHECK(Notes(s, 4, 8).size() == 16);
    double m[4];
    s.lfo[kTRest].on = 0; Modulated(s, 1.0, 120, m); CHECK(m[3] == s.rest);
  }

  // ---- playback in blocks: the same notes whatever the block size, offs balance, ties across blocks
  {
    Settings s = base; s.variation = 50; s.legato = 40; s.rest = 15; s.harmony = 30; s.triplets = 1; s.length = 13;
    s.lfo[0].on = 1; s.lfo[0].amount = 40; s.lfo[1].on = 1; s.lfo[1].sync = 0; s.lfo[1].hz = 0.3f;
    Played a = Play(s, 8.0, 512), b = Play(s, 8.0, 37), c = Play(s, 8.0, 4096);
    CHECK((int)a.ons.size() == a.offs && (int)b.ons.size() == b.offs && (int)c.ons.size() == c.offs);
    // the last block runs a little past 8 s, by a different amount for each block size: compare the first 8 s
    for (Played* x : { &a, &b, &c }) while (!x->ons.empty() && x->ons.back().first >= 16.0 - 1e-9) x->ons.pop_back();
    CHECK(!a.ons.empty());
    CHECK(a.ons.size() == b.ons.size() && a.ons.size() == c.ons.size());
    for (size_t i = 0; i < std::min(a.ons.size(), b.ons.size()); i++) CHECK(a.ons[i].second == b.ons[i].second);
    const auto direct = Notes(s, 0, 16.0);   // 8 s at 120 BPM
    CHECK(direct.size() == a.ons.size());
    std::printf("played %zu notes in 8 s (block 512), up to %d at once\n", a.ons.size(), a.maxSounding);
  }

  // ---- the host loops a bar or locates: no stuck notes, the pattern follows the song position
  {
    Settings s = base; s.legato = 60;
    Player p; p.Reset(48000);
    std::vector<MidiOut> out;
    std::map<int, int> on;
    auto run = [&](double ppq, int n) { out.clear(); p.Process(s, true, ppq, 120, 0, n, out);
      for (auto& m : out) { if ((m.status & 0xF0) == 0x90) on[m.data1]++; else if ((m.status & 0xF0) == 0x80) on[m.data1]--; } };
    double q = 0; const double step = 512 * 120.0 / 60.0 / 48000;
    for (int i = 0; i < 300; i++) { run(q, 512); q += step; if (q >= 4.0) q -= 4.0; }   // loop bar 1
    run(17.0, 512);   // locate
    out.clear(); p.Process(s, false, 17.1, 120, 0, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x80) on[m.data1]--;
    for (auto& kv : on) CHECK(kv.second == 0);
    // what plays at bar 5 is what Collect says for bar 5, however we got there
    Player p2; p2.Reset(48000); out.clear(); p2.Process(s, true, 16.0, 120, 0, 48000, out);
    std::vector<int> a, b;
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) a.push_back(m.data1);
    for (auto& e : Notes(s, 16.0, 16.0 + 48000 * 120.0 / 60.0 / 48000)) b.push_back(e.note);
    CHECK(a == b);
  }

  // ---- what's playing now
  {
    Settings s = base; s.rest = 0; s.legato = 0; std::memset(s.prob, 0, 12); s.prob[0] = 100; s.low = s.high = 60;
    Now n = NowAt(s, 120, 2, 0.3);
    CHECK(!n.rest && n.pitch == 62 && n.step == 2 && !n.tied);
    s.legato = 100; n = NowAt(s, 120, 0, 2.1);
    CHECK(n.tied && n.pitch == 60 && n.step == 9);
    s.rest = 100; n = NowAt(s, 120, 0, 1.0);
    CHECK(n.rest && n.pitch < 0);
  }

  // ---- MIDI export: a valid file with the notes Collect gives
  {
    Settings s = base; s.harmony = 50;
    const auto f = ExportMidi(s, 4, 120, 0);
    CHECK(f.size() > 22 && std::memcmp(f.data(), "MThd", 4) == 0 && std::memcmp(f.data() + 14, "MTrk", 4) == 0);
    int ons = 0, offs = 0;
    const auto v = Notes(s, 0, 16);
    // walk the track
    size_t i = 22; bool ok = true;
    while (i < f.size() && ok) {
      uint32_t d = 0; do { d = (d << 7) | (f[i] & 0x7F); } while (f[i++] & 0x80);
      const uint8_t st = f[i];
      if (st == 0xFF) { const uint8_t ty = f[i + 1], ln = f[i + 2]; i += 3 + ln; if (ty == 0x2F) break; }
      else if ((st & 0xF0) == 0x90) { ons++; i += 3; }
      else if ((st & 0xF0) == 0x80) { offs++; i += 3; }
      else ok = false;
    }
    CHECK(ok);
    CHECK(ons == (int)v.size());
    CHECK(offs == ons);
  }

  // ---- settings at their limits don't misbehave
  {
    Settings s = base; s.length = 2; s.noteValue = kV1; s.variation = -100;
    CHECK(Notes(s, 0, 4).size() == 8 || Notes(s, 0, 4).size() <= 8);
    s.length = 64; s.noteValue = kV32; s.variation = 100; s.allow32 = 1;
    CHECK(Notes(s, 0, 16).size() <= 128);
    s.low = 0; s.high = 127; s.harmony = 100; s.harmMask = 0x1F;
    for (auto& e : Notes(s, 0, 16, 6)) CHECK(e.note <= 127);
  }

  if (gFails) { std::printf("%d check(s) failed\n", gFails); return 1; }
  std::printf("all engine tests passed\n");
  return 0;
}
