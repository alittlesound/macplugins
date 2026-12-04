// OddArp engine tests: run with tests/run_tests.sh
// SPDX-License-Identifier: MIT
#include "oddarp_engine.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <vector>
using namespace oarp;

static int gFail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); gFail++; } } while (0)

static std::vector<Held> Chord(std::initializer_list<int> notes) {
  std::vector<Held> h; uint32_t o = 0;
  for (int n : notes) h.push_back({ (uint8_t)n, 100, 1, ++o });
  return h;
}
static std::vector<int> Seq(const Settings& s, const std::vector<Held>& h) {
  int buf[kMaxSeq]; const int n = Sequence(s, h.data(), (int)h.size(), buf, nullptr); return std::vector<int>(buf, buf + n);
}
static std::vector<NoteEvent> Arp(const Settings& s, const std::vector<Held>& h, double a, double b) {
  std::vector<NoteEvent> v; CollectArp(s, h.data(), (int)h.size(), 0, a, b, v); return v;
}

static void TestModes()
{
  Settings s;
  const auto ceg = Chord({ 64, 60, 67 });   // pressed E, C, G
  s.mode = kUp; CHECK((Seq(s, ceg) == std::vector<int>{ 60, 64, 67 }));
  s.mode = kDown; CHECK((Seq(s, ceg) == std::vector<int>{ 67, 64, 60 }));
  s.mode = kUpDown; CHECK((Seq(s, ceg) == std::vector<int>{ 60, 64, 67, 64 }));
  s.mode = kDownUp; CHECK((Seq(s, ceg) == std::vector<int>{ 67, 64, 60, 64 }));
  s.mode = kAsPlayed; CHECK((Seq(s, ceg) == std::vector<int>{ 64, 60, 67 }));
  s.mode = kConverge; CHECK((Seq(s, Chord({ 60, 62, 64, 65 })) == std::vector<int>{ 60, 65, 62, 64 }));
  s.mode = kDiverge; CHECK((Seq(s, Chord({ 60, 62, 64, 65 })) == std::vector<int>{ 64, 62, 65, 60 }));
  s.mode = kPinky; CHECK((Seq(s, ceg) == std::vector<int>{ 60, 67, 64, 67 }));
  s.mode = kUp; s.octaves = 2; CHECK((Seq(s, ceg) == std::vector<int>{ 60, 64, 67, 72, 76, 79 }));
  s.octaveOrder = kOctDown; CHECK((Seq(s, ceg) == std::vector<int>{ 48, 52, 55, 60, 64, 67 }));
  s.octaves = 1; s.mode = kChord;
  int chord = 0, buf[kMaxSeq];
  const int n = Sequence(s, ceg.data(), 3, buf, &chord);
  CHECK(n == 3 && chord == 3);
  // the arp plays the sequence at the rate: 1/16 -> 4 a beat
  s.mode = kUp;
  auto v = Arp(s, ceg, 0, 1);
  CHECK(v.size() == 4 && v[0].note == 60 && v[1].note == 64 && v[2].note == 67 && v[3].note == 60);
  CHECK(std::fabs(v[1].ppq - 0.25) < 1e-9 && std::fabs(v[0].length - 0.25 * 0.6) < 1e-9);
  s.mode = kChord;
  v = Arp(s, ceg, 0, 0.25);
  CHECK(v.size() == 3);
  s.mode = kRandom;
  std::set<int> seen; for (auto& e : Arp(s, ceg, 0, 16)) seen.insert(e.note);
  CHECK(seen == (std::set<int>{ 60, 64, 67 }));
}

static void TestChances()
{
  Settings s;
  const auto c = Chord({ 60 });
  s.noteChance = 50;
  int n = (int)Arp(s, c, 0, 100).size();
  CHECK(n > 160 && n < 240);
  // lanes multiply the knobs; "Knobs only" ignores them; "Lanes only" ignores the knobs
  for (auto& l : s.lanes) l.note = 0;
  CHECK(Arp(s, c, 0, 10).empty());
  s.source = kKnobs;
  n = (int)Arp(s, c, 0, 100).size();
  CHECK(n > 160 && n < 240);
  s.source = kLanes; s.noteChance = 0; s.ratchetChance = 100;   // knobs don't count; untouched lanes stay off
  for (int i = 0; i < kLaneSteps; i++) s.lanes[i].note = (i % 2) ? 100 : 0;   // fixed points: every other step
  auto v = Arp(s, c, 0, 4);
  CHECK(v.size() == 8);
  for (auto& e : v) CHECK(((int)std::lround(e.ppq * 4)) % 2 == 1);
  // muted note chance: every note plays, even with Lanes only
  s.laneMute |= 1 << kLNote;
  CHECK(Arp(s, c, 0, 4).size() == 16);
  s.source = kBoth; s.noteChance = 100; s.ratchetChance = 0;
  CHECK(Arp(s, c, 0, 4).size() == 16);
}

static void TestJumpsRatchetsGate()
{
  Settings s;
  const auto c = Chord({ 60 });
  s.jumpChance = 100; s.jumpMin = -1; s.jumpMax = 2;
  std::set<int> notes; bool marked = true;
  for (auto& e : Arp(s, c, 0, 50)) { notes.insert(e.note); marked &= e.jumped; }
  CHECK(notes == (std::set<int>{ 48, 72, 84 }) && marked);
  s.jumpChance = 0;
  for (auto& l : s.lanes) l.octave = 1;
  CHECK(Arp(s, c, 0, 1)[0].note == 72);          // the octave lane's fixed shift
  for (auto& l : s.lanes) l.octave = 0;
  // ratchets: a count from the range for every note
  s.ratchetChance = 100; s.repMin = 2; s.repMax = 5;
  s.laneMute = 1 << kLRepeats;                    // ratchet lane on (100%), repeats from the knob's range
  std::map<int, int> counts;
  std::map<int64_t, int> perTick;
  for (auto& e : Arp(s, c, 0, 100)) perTick[(int64_t)std::floor(e.ppq * 4 + 1e-9)]++;
  for (auto& kv : perTick) counts[kv.second]++;
  CHECK(counts.size() == 4 && counts.begin()->first == 2 && counts.rbegin()->first == 5);
  // per-step range from the lane
  s.laneMute = 0;
  for (auto& l : s.lanes) { l.repMin = 3; l.repMax = 3; }
  perTick.clear();
  for (auto& e : Arp(s, c, 0, 10)) perTick[(int64_t)std::floor(e.ppq * 4 + 1e-9)]++;
  bool three = true; for (auto& kv : perTick) three &= kv.second == 3;
  CHECK(three);
  s.ratchetChance = 0;
  // gate: chance to change, within the range (gate lanes muted: the knobs alone)
  s.laneMute = (1 << kLGate) | (1 << kLGateChance);
  s.gateChance = 100; s.gateMin = 20; s.gateMax = 40;
  bool inRange = true;
  for (auto& e : Arp(s, c, 0, 20)) inRange &= e.length >= 0.25 * 0.2 - 1e-9 && e.length <= 0.25 * 0.4 + 1e-9;
  CHECK(inRange);
}

static void TestCaptureSeed()
{
  Settings s;
  const auto c = Chord({ 60, 64, 67 });
  s.noteChance = 60; s.jumpChance = 40; s.jumpMin = -1; s.jumpMax = 1; s.mode = kRandom;
  auto pat = [&](double a, double b) { std::vector<int> v; for (auto& e : Arp(s, c, a, b)) v.push_back((int)std::lround((e.ppq - a) * 4) * 1000 + e.note); return v; };
  const auto heard = pat(6, 8);
  s.capture = 1; s.captureLen = 8; s.captureAt = 8;
  CHECK(pat(8, 10) == heard && pat(20, 22) == heard);
  s.slip = 40;
  int differ = 0; for (int k = 1; k < 20; k++) if (pat(8 + 2 * k, 10 + 2 * k) != heard) differ++;
  CHECK(differ > 10);
  s.capture = 0; s.slip = 0;
  s.seedLocked = 1; s.laneSteps = 8; s.mode = kUp; s.noteChance = 50; s.jumpChance = 0;
  // locked: repeats every laneSteps x sequence length
  const int cycleTicks = 8 * 3;
  auto a = pat(0, cycleTicks / 4.0), b = pat(cycleTicks / 4.0 * 5, cycleTicks / 4.0 * 6);
  CHECK(a == b);
}

static void TestPlayer()
{
  Settings s;
  s.ratchetChance = 50; s.repMin = 2; s.repMax = 4; s.noteChance = 80; s.gate = 90; s.swing = 58;
  const double sr = 48000, tempo = 128, pps = tempo / 60.0 / sr;
  for (int bs : { 64, 256, 333, 1024 }) {
    Player p; p.Reset(sr);
    std::vector<MidiOut> out;
    std::map<int, int> held; int ons = 0, offs = 0; bool ok = true;
    p.NoteOn(1, 60, 100, 0); p.NoteOn(1, 64, 90, 0); p.NoteOn(1, 67, 80, 0);
    long f = 0;
    while (f * pps < 16.0) {
      out.clear();
      p.Process(s, true, f * pps, tempo, bs, out);
      for (auto& m : out) { const int k = m.data1; if ((m.status & 0xF0) == 0x90) { ons++; held[k]++; } else { offs++; held[k]--; if (held[k] < 0) ok = false; } if (m.offset < 0 || m.offset >= bs) ok = false; }
      f += bs;
    }
    out.clear();
    p.Process(s, false, 0, tempo, bs, out);   // transport stops: everything ends
    for (auto& m : out) if ((m.status & 0xF0) == 0x80) { offs++; held[m.data1]--; }
    std::vector<NoteEvent> exp; std::vector<Held> h = Chord({ 60, 64, 67 });
    CollectArp(s, h.data(), 3, 0, 0, f * pps, exp);
    CHECK(ok);
    CHECK(ons == (int)exp.size());
    CHECK(ons == offs);
  }
  // stopped transport: the arp runs on its own clock; keys up: it stops; Hold keeps the chord
  Player p; p.Reset(sr);
  std::vector<MidiOut> out;
  p.NoteOn(1, 60, 100, 0);
  int ons = 0;
  for (int i = 0; i < 400; i++) { out.clear(); p.Process(s, false, 0, 120, 480, out); for (auto& m : out) if ((m.status & 0xF0) == 0x90) ons++; }
  CHECK(ons > 20);
  p.NoteOff(1, 60);
  ons = 0;
  for (int i = 0; i < 100; i++) { out.clear(); p.Process(s, false, 0, 120, 480, out); for (auto& m : out) if ((m.status & 0xF0) == 0x90) ons++; }
  CHECK(ons == 0);
  s.hold = 1;
  p.NoteOn(1, 62, 100, 0); p.NoteOn(1, 65, 100, 0);
  out.clear(); p.Process(s, false, 0, 120, 480, out);
  p.NoteOff(1, 62); p.NoteOff(1, 65);
  ons = 0;
  for (int i = 0; i < 400; i++) { out.clear(); p.Process(s, false, 0, 120, 480, out); for (auto& m : out) if ((m.status & 0xF0) == 0x90) ons++; }
  CHECK(ons > 20);
  Held hh[kMaxHeld];
  CHECK(p.Held(hh, kMaxHeld) == 2);
  p.NoteOn(1, 70, 100, 0);                       // a new chord replaces the held one
  CHECK(p.Held(hh, kMaxHeld) == 1 && hh[0].note == 70);
}

// a host whose positions drift from the plug-in's sample rate (8%): no notes lost, none doubled
static void TestDrift()
{
  Settings s;
  Player p; p.Reset(48000);
  std::vector<MidiOut> out;
  p.NoteOn(1, 60, 100, 0); p.NoteOn(1, 64, 100, 0); p.NoteOn(1, 67, 100, 0);
  const double hostPps = 120.0 / 60.0 / 44100.0;   // the host thinks it runs at 44.1 kHz
  int ons = 0; std::vector<int> order;
  for (long f = 0; f * hostPps < 16.0; f += 512) {
    out.clear();
    p.Process(s, true, f * hostPps, 120, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) { ons++; order.push_back(m.data1); }
  }
  CHECK(ons >= 63 && ons <= 65);
  bool up = true; for (size_t i = 0; i < order.size(); i++) up &= order[i] == (int[]){ 60, 64, 67 }[i % 3];
  CHECK(up);   // the arp kept its place (no restarts)
}

// real time: a ratchet's hits come out at their own times, not squeezed into one block
static void TestRealtimeRatchets()
{
  Settings s;
  s.ratchetChance = 100; s.repMin = 4; s.repMax = 4; s.laneMute = 0;
  for (auto& l : s.lanes) { l.repMin = 4; l.repMax = 4; }
  Player p; p.Reset(48000);
  std::vector<MidiOut> out;
  p.NoteOn(1, 60, 100, 0);
  const double pps = 120.0 / 60.0 / 48000.0;
  std::vector<double> times;
  for (long f = 0; f * pps < 4.0; f += 512) {
    out.clear();
    p.Process(s, true, f * pps, 120, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) times.push_back((f + m.offset) * pps);
  }
  CHECK(times.size() >= 60);
  bool spaced = true;   // four hits per 1/16 (0.25 beat): about 1/16 of a beat apart
  for (size_t i = 1; i < times.size(); i++) spaced &= times[i] - times[i - 1] > 0.05;
  CHECK(spaced);
  // a small skip in the host's position: the arp stays on the bar's grid (locked to the song position)
  Settings u; u.mode = kUp;
  Player q; q.Reset(48000);
  q.NoteOn(1, 60, 100, 0); q.NoteOn(1, 64, 100, 0); q.NoteOn(1, 67, 100, 0);
  int n = 0; bool onGrid = true;
  double pos = 0;
  for (int b = 0; b < 400; b++) {
    out.clear();
    q.Process(u, true, pos, 120, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) {
      const double t = (pos + m.offset * pps) * 4.0;   // in 1/16 steps
      onGrid &= std::fabs(t - std::round(t)) < 0.02;
      n++;
    }
    pos += 512 * pps + (b == 200 ? 0.3 : 0.0);   // the host skips ahead once
  }
  CHECK(n > 25 && onGrid);
}

static void TestExport()
{
  Settings s;
  auto c = Chord({ 60, 64, 67 });
  auto f = ExportMidi(s, c.data(), 3, 2, 120, 0);
  int ons = 0;
  for (size_t i = 0; i + 2 < f.size(); i++) if (f[i] == 0x90) ons++;
  CHECK(f.size() > 22 && f[0] == 'M' && ons == 32);
}

int main()
{
  TestModes();
  TestChances();
  TestJumpsRatchetsGate();
  TestCaptureSeed();
  TestPlayer();
  TestDrift();
  TestRealtimeRatchets();
  TestExport();
  std::printf(gFail ? "%d check(s) failed\n" : "all arp engine tests passed\n", gFail);
  return gFail ? 1 : 0;
}
