// Oddstep engine tests: run with tests/run_tests.sh
// SPDX-License-Identifier: MIT
#include "oddstep_engine.h"
#include <cstdio>
#include <cmath>
#include <map>
#include <set>
#include <vector>
using namespace odd;

static int gFail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); gFail++; } } while (0)

static Pattern Fresh() { Pattern p; InitPattern(p); return p; }

static std::vector<NoteEvent> Notes(const Pattern& p, double a, double b) { std::vector<NoteEvent> v; CollectNotes(p, a, b, v); return v; }

static void TestScales()
{
  const uint16_t minor = ScaleMask(1, 0);
  CHECK(DegreeToNote(48, 0, minor, 0) == 48);
  CHECK(DegreeToNote(48, 0, minor, 1) == 50);
  CHECK(DegreeToNote(48, 0, minor, 2) == 51);
  CHECK(DegreeToNote(48, 0, minor, 7) == 60);
  CHECK(DegreeToNote(48, 0, minor, -1) == 46);
  CHECK(DegreeToNote(48, 0, minor, -7) == 36);
  CHECK(DegreeToNote(50, 2, ScaleMask(0, 0), 0) == 50);   // D major from D3
  CHECK(DegreeToNote(49, 2, ScaleMask(0, 0), 0) == 38);   // root below base
  CHECK(ScaleMask(14, 0) == 1);                           // empty custom keeps the root
  CHECK(DegreeToNote(60, 0, 1, 2) == 84);
}

static void TestChance()
{
  Pattern p = Fresh();
  p.length = 16;
  p.tracks[0].steps[0].on = 1;
  p.tracks[0].steps[0].chance = 100;
  p.tracks[1].steps[4].on = 1;
  p.tracks[1].steps[4].chance = 0;
  p.tracks[2].steps[8].on = 1;
  p.tracks[2].steps[8].chance = 50;
  int a = 0, b = 0, c = 0;
  for (auto& n : Notes(p, 0, 400)) { if (n.track == 0) a++; if (n.track == 1) b++; if (n.track == 2) c++; }
  CHECK(a == 100);
  CHECK(b == 0);
  CHECK(c > 35 && c < 65);
  // unlocked: the same song position always rolls the same (bounces repeat), loops differ
  CHECK(Notes(p, 0, 400).size() == Notes(p, 0, 400).size());
  // locked: every loop identical
  p.seedLocked = 1;
  std::set<int> perLoop;
  for (int loop = 0; loop < 50; loop++) perLoop.insert((int)Notes(p, loop * 4.0, loop * 4.0 + 4.0).size());
  CHECK(perLoop.size() == 1);
  // a new seed gives a different set of rolls
  p.seedLocked = 0;
  std::vector<int> s1, s2;
  for (auto& n : Notes(p, 0, 400)) if (n.track == 2) s1.push_back((int)std::lround(n.ppq * 4));
  p.seed = 77;
  for (auto& n : Notes(p, 0, 400)) if (n.track == 2) s2.push_back((int)std::lround(n.ppq * 4));
  CHECK(s1 != s2);
}

static void TestTiming()
{
  Pattern p = Fresh();
  p.length = 16;
  for (int i = 0; i < 4; i++) p.tracks[0].steps[i].on = 1;
  p.swing = 75;
  auto v = Notes(p, 0, 1);
  CHECK(v.size() == 4);
  if (v.size() == 4) {
    CHECK(std::fabs(v[0].ppq - 0.0) < 1e-9);
    CHECK(std::fabs(v[1].ppq - 0.375) < 1e-9);   // 0.25 + half a step of swing
    CHECK(std::fabs(v[2].ppq - 0.5) < 1e-9);
  }
  p.swing = 50;
  p.tracks[0].swing = 60;                          // own swing
  v = Notes(p, 0, 1);
  CHECK(v.size() == 4 && std::fabs(v[1].ppq - 0.3) < 1e-9);
  p.tracks[0].swing = -1;
  p.tracks[0].steps[2].nudge = -20;
  p.tracks[0].steps[3].nudge = 40;
  v = Notes(p, 0, 1);
  CHECK(v.size() == 4 && std::fabs(v[2].ppq - 0.45) < 1e-9 && std::fabs(v[3].ppq - 0.85) < 1e-9);
  // an early step 0 of the next loop is found from the previous block
  p.tracks[0].steps[0].nudge = -50;
  v = Notes(p, 3.8, 4.0);
  CHECK(v.size() == 1 && std::fabs(v[0].ppq - 3.875) < 1e-9);
  // divisions
  Pattern q = Fresh();
  q.length = 4;
  q.tracks[0].steps[1].on = 1;
  q.tracks[0].division = kDiv8;
  v = Notes(q, 0, 2);
  CHECK(v.size() == 1 && std::fabs(v[0].ppq - 0.5) < 1e-9);
}

static void TestLengthsAndDirections()
{
  Pattern p = Fresh();
  p.length = 4;
  p.tracks[0].steps[0].on = 1;
  p.tracks[1].length = 3;              // polymeter
  p.tracks[1].steps[0].on = 1;
  int a = 0, b = 0;
  for (auto& n : Notes(p, 0, 3)) { if (n.track == 0) a++; else if (n.track == 1) b++; } // 12 steps
  CHECK(a == 3 && b == 4);
  std::vector<int> seq;
  p.tracks[2].direction = kPendulum;
  for (int c = 0; c < 8; c++) seq.push_back(StepForCount(p, 2, c));
  CHECK((seq == std::vector<int>{ 0, 1, 2, 3, 2, 1, 0, 1 }));
  seq.clear();
  p.tracks[2].direction = kBackward;
  for (int c = 0; c < 5; c++) seq.push_back(StepForCount(p, 2, c));
  CHECK((seq == std::vector<int>{ 3, 2, 1, 0, 3 }));
  p.tracks[2].direction = kRandom;
  bool inRange = true;
  for (int c = 0; c < 200; c++) { int s = StepForCount(p, 2, c); inRange &= s >= 0 && s < 4; }
  CHECK(inRange);
  p.length = 1;
  CHECK(StepForCount(p, 3, 5) == 0);
}

static void TestRatchetsGatePitch()
{
  Pattern p = Fresh();
  p.length = 1;
  Step& s = p.tracks[0].steps[0];
  s.on = 1; s.ratchet = 3; s.ratchetChance = 100;
  auto v = Notes(p, 0, 0.25);
  CHECK(v.size() == 3);
  if (v.size() == 3) CHECK(std::fabs(v[1].ppq - 0.25 / 3) < 1e-9 && v[0].length <= 0.25 / 3);
  s.ratchetType = kAccel;
  v = Notes(p, 0, 0.25);
  CHECK(v.size() == 3 && (v[1].ppq - v[0].ppq) > (v[2].ppq - v[1].ppq));
  s.ratchetType = kDecel;
  v = Notes(p, 0, 0.25);
  CHECK(v.size() == 3 && (v[1].ppq - v[0].ppq) < (v[2].ppq - v[1].ppq));
  s.ratchetChance = 0;
  CHECK(Notes(p, 0, 0.25).size() == 1);
  // gate length and tie
  s.ratchet = 1; s.gate = 50;
  v = Notes(p, 0, 0.25);
  CHECK(v.size() == 1 && std::fabs(v[0].length - 0.125) < 1e-9);
  s.tie = 1;
  v = Notes(p, 0, 0.25);
  CHECK(v.size() == 1 && v[0].length > 0.25);
  // drum keeps its note; melodic follows the scale
  CHECK(v.size() == 1 && v[0].note == 36 && v[0].channel == 1);
  Pattern m = Fresh();
  m.length = 1;
  m.tracks[4].steps[0].on = 1;
  m.tracks[4].steps[0].pitch = 2;     // Eb3 in C minor from C3 (60)
  v = Notes(m, 0, 0.25);
  CHECK(v.size() == 1 && v[0].note == 63 && v[0].channel == 5);
  m.tracks[4].steps[0].pitchVarChance = 100;
  m.tracks[4].steps[0].pitchRange = 2;
  std::set<int> heard;
  for (auto& n : Notes(m, 0, 100)) heard.insert(n.note);
  CHECK(!heard.count(63) && heard.size() >= 3);
  for (int n : heard) CHECK(n >= 60 && n <= 67);
}

// block-by-block playback gives exactly the notes CollectNotes gives, whatever the block size
static void TestPlayerBlocks()
{
  Pattern p = Fresh();
  p.length = 16;
  for (int t = 0; t < 8; t++)
    for (int i = 0; i < 16; i++) {
      Step& s = p.tracks[t].steps[i];
      s.on = (i + t) % 3 == 0;
      s.chance = 70; s.ratchet = 1 + (i % 4); s.ratchetChance = 50;
      s.nudge = (int8_t)((i % 5) * 10 - 20); s.gate = 30 + i * 4;
    }
  p.swing = 58;
  const double sr = 48000, tempo = 123;
  const double ppqPerSample = tempo / 60.0 / sr;
  const double total = 32.0;
  auto expected = Notes(p, 0, total);
  for (int bs : { 64, 128, 333, 512, 1024 }) {
    Player pl; pl.Reset(sr);
    std::vector<MidiOut> out;
    int ons = 0, offs = 0;
    std::map<int, int> held;
    long frame = 0;
    bool ok = true;
    while (frame * ppqPerSample < total) {
      out.clear();
      pl.Process(p, true, frame * ppqPerSample, tempo, bs, out);
      for (auto& m : out) {
        const int key = ((m.status & 15) << 8) | m.data1;
        if ((m.status & 0xF0) == 0x90) { ons++; held[key]++; }
        else { offs++; held[key]--; if (held[key] < 0) ok = false; }
        if (m.offset < 0 || m.offset >= bs) ok = false;
      }
      frame += bs;
    }
    out.clear();
    pl.Process(p, false, 0, tempo, bs, out);        // stop: everything ends
    for (auto& m : out) { offs++; held[((m.status & 15) << 8) | m.data1]--; }
    CHECK(ok);
    CHECK(ons == (int)expected.size());
    CHECK(ons == offs);
    bool zero = true; for (auto& kv : held) zero &= kv.second == 0;
    CHECK(zero);
  }
}

static void TestPlayerLoopAndScale()
{
  Pattern p = Fresh();
  p.length = 16;
  p.tracks[4].steps[0].on = 1;
  p.tracks[4].steps[0].tie = 1;   // long note across the loop point
  Player pl; pl.Reset(44100);
  std::vector<MidiOut> out;
  const double tempo = 120, pps = tempo / 60.0 / 44100;
  pl.Process(p, true, 0.0, tempo, 512, out);
  CHECK(out.size() == 1 && (out[0].status & 0xF0) == 0x90);
  out.clear();
  pl.Process(p, true, 2.0, tempo, 512, out);      // jump: the held note ends at offset 0
  CHECK(!out.empty() && (out[0].status & 0xF0) == 0x80 && out[0].offset == 0);
  // scale change waits for the bar line
  Player q; q.Reset(44100);
  Pattern s = Fresh();
  s.length = 16;
  for (int i = 0; i < 16; i++) { s.tracks[4].steps[i].on = 1; s.tracks[4].steps[i].pitch = 2; }
  out.clear();
  double pos = 0.0;
  q.Process(s, true, pos, tempo, 512, out); pos += 512 * pps;
  s.scale = 0;   // major: degree 2 is E (52) instead of Eb (51)
  int before = 0, after = 0;
  while (pos < 8.0) {
    out.clear();
    q.Process(s, true, pos, tempo, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) {
      const double at = pos + m.offset * pps;
      if (at < 3.99) { CHECK(m.data1 == 63); before++; } else if (at > 4.01) { CHECK(m.data1 == 64); after++; }
    }
    pos += 512 * pps;
  }
  CHECK(before > 10 && after > 10);
}

static void TestExport()
{
  Pattern p = Fresh();
  p.length = 16;
  p.seedLocked = 1;
  for (int i = 0; i < 16; i += 4) p.tracks[0].steps[i].on = 1;
  p.tracks[5].steps[2].on = 1;
  auto f = ExportMidi(p, 2, -1, 120);
  CHECK(f.size() > 22 && f[0] == 'M' && f[1] == 'T' && f[2] == 'h' && f[3] == 'd');
  int ons = 0; std::set<int> chans;
  // walk the track
  size_t i = 22; uint8_t run = 0;
  while (i < f.size()) {
    while (f[i] & 0x80) { i++; }
    i++;                                       // delta
    uint8_t st = f[i];
    if (st == 0xFF) { uint8_t ty = f[i + 1]; size_t len = f[i + 2]; i += 3 + len; if (ty == 0x2F) break; continue; }
    run = st; i++;
    if ((run & 0xF0) == 0x90) { ons++; chans.insert(run & 15); }
    i += 2;
  }
  CHECK(ons == 10);
  CHECK(chans.size() == 2 && chans.count(0) && chans.count(5));
  auto one = ExportMidi(p, 2, 5, 120);
  CHECK(one.size() < f.size());
}

// Capture replays the last N steps heard; Slip lets some of them roll afresh; muted lanes are ignored
static void TestCaptureSlipMutes()
{
  Pattern p = Fresh();
  p.length = 16;
  for (int i = 0; i < 16; i++) { p.tracks[0].steps[i].on = 1; p.tracks[0].steps[i].chance = 50; }
  auto pattern = [&](double a, double b) { std::vector<int> v; for (auto& n : Notes(p, a, b)) if (n.track == 0) v.push_back((int)std::lround((n.ppq - a) * 4)); return v; };
  const auto heard = pattern(8.0, 10.0);          // the 8 steps before the capture point (ppq 10 = step 40)
  p.capture = 1; p.captureLen = 8; p.captureAt = 10.0;
  CHECK(pattern(10.0, 12.0) == heard);
  CHECK(pattern(30.0, 32.0) == heard);
  CHECK(pattern(8.0, 10.0) == heard);             // before the capture point nothing changes
  p.slip = 50;
  int differ = 0;
  for (int k = 0; k < 20; k++) if (pattern(12.0 + k * 2, 14.0 + k * 2) != heard) differ++;
  CHECK(differ > 10);
  CHECK(pattern(10.0, 12.0) == heard);            // the first pass is always as captured
  // a captured melody keeps its pitches
  Pattern m = Fresh();
  m.length = 16;
  for (int i = 0; i < 16; i++) { Step& s = m.tracks[4].steps[i]; s.on = 1; s.pitch = (int8_t)(i % 7); s.pitchVarChance = 50; s.pitchRange = 3; }
  auto notes = [&](double a, double b) { std::vector<int> v; for (auto& n : Notes(m, a, b)) v.push_back(n.note); return v; };
  const auto mel = notes(4.0, 5.0);
  m.capture = 1; m.captureLen = 4; m.captureAt = 5.0;
  CHECK(notes(5.0, 6.0) == mel && notes(9.0, 10.0) == mel);
  // lane mutes
  Pattern q = Fresh();
  q.length = 1;
  Step& s = q.tracks[0].steps[0];
  s.on = 1; s.chance = 0; s.velocity = 20; s.ratchet = 3; s.ratchetChance = 100; s.gate = 10;
  CHECK(Notes(q, 0, 0.25).empty());
  q.tracks[0].laneMute = 1u << kLaneNote;
  auto v = Notes(q, 0, 0.25);
  CHECK(v.size() == 3 && v[0].velocity == 20);
  q.tracks[0].laneMute |= (1u << kLaneRatchet) | (1u << kLaneVelocity) | (1u << kLaneGate);
  v = Notes(q, 0, 0.25);
  CHECK(v.size() == 1 && v[0].velocity == 100 && std::fabs(v[0].length - 0.125) < 1e-9);
  q.tracks[0].laneMute = 1u << kLaneRatchetChance;
  s.chance = 100; s.ratchetChance = 0;
  CHECK(Notes(q, 0, 0.25).size() == 3);           // chance lane off: the repeats always happen
  // Drag MIDI of a captured loop starts at the capture point
  const auto f1 = ExportMidi(p, 2, -1, 120, 10.0);
  p.slip = 0;
  const auto f2 = ExportMidi(p, 2, -1, 120, 10.0);
  CHECK(!f1.empty() && !f2.empty());
}

static void TestDrift()
{
  Pattern p = Fresh();
  p.length = 16;
  for (int i = 0; i < 16; i++) p.tracks[0].steps[i].on = 1;
  Player pl; pl.Reset(48000);
  std::vector<MidiOut> out;
  const double hostPps = 120.0 / 60.0 / 44100.0;
  int ons = 0;
  for (long f = 0; f * hostPps < 16.0; f += 512) {
    out.clear();
    pl.Process(p, true, f * hostPps, 120, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) ons++;
  }
  CHECK(ons == 64 || ons == 65);   // 64 steps, plus the next bar's first when the last block reaches past beat 16
}

static void TestRealtimeRatchets()
{
  Pattern p = Fresh();
  p.length = 1;
  p.tracks[0].steps[0].on = 1; p.tracks[0].steps[0].ratchet = 4; p.tracks[0].steps[0].ratchetChance = 100;
  Player pl; pl.Reset(48000);
  std::vector<MidiOut> out;
  const double pps = 120.0 / 60.0 / 48000.0;
  std::vector<double> times;
  for (long f = 0; f * pps < 4.0; f += 512) {
    out.clear();
    pl.Process(p, true, f * pps, 120, 512, out);
    for (auto& m : out) if ((m.status & 0xF0) == 0x90) times.push_back((f + m.offset) * pps);
  }
  if (times.size() < 64 || times.size() > 68) std::printf("ratchet hits: %zu\n", times.size());
  CHECK(times.size() >= 64 && times.size() <= 68);   // 16 steps x 4, plus the next step if the last block reaches it
  bool spaced = true;
  for (size_t i = 1; i < times.size(); i++) spaced &= times[i] - times[i - 1] > 0.05;
  CHECK(spaced);
}

int main()
{
  TestScales();
  TestChance();
  TestTiming();
  TestLengthsAndDirections();
  TestRatchetsGatePitch();
  TestPlayerBlocks();
  TestPlayerLoopAndScale();
  TestExport();
  TestCaptureSlipMutes();
  TestDrift();
  TestRealtimeRatchets();
  std::printf(gFail ? "%d check(s) failed\n" : "all engine tests passed\n", gFail);
  return gFail ? 1 : 0;
}
