// OddArp - the editor (layout from the approved mockup "OddArp – arpeggiator", at 4/3 scale)
// SPDX-License-Identifier: MIT
#include "ArpUI.h"
#include "Controls.h"     // shared with Oddstep (../Oddstep/src/ui)
#include "../OddArp.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace oddarp { namespace ui {
using namespace oddplug::ui;
using oarp::Settings;
using oarp::LaneStep;

namespace {

constexpr float kPad = 28, kHeaderH = 80;
constexpr float kArpL = 28, kArpR = 532, kChanceL = 552, kChanceR = 1572, kPanelT = 100, kPanelB = 516;
constexpr float kNotesT = 532, kNotesB = 592;
constexpr float kTabsT = 612, kTabsB = 656, kLanesT = 672, kLaneH = 140;
constexpr float kHeadR = 294, kGridL = 312, kCellW = 46, kCellPitch = 51, kBeatGap = 10;
float CellX(int j) { return kGridL + j * kCellPitch + (j / 4) * kBeatGap; }
constexpr float kGridR = kGridL + 15 * kCellPitch + 3 * kBeatGap + kCellW;
int ColAt(float x) { for (int j = 0; j < 16; j++) if (x >= CellX(j) - 2 && x < CellX(j) + kCellW + 3) return j; return -1; }

const char* const kOctOrderNames[3] = { "Up", "Down", "Up & down" };
const char* const kTypeNames[4] = { "Even", "Accel", "Decel", "Any" };
const char* const kSourceNames[3] = { "Knobs + lanes", "Knobs only", "Lanes only" };

std::string Pct(int v) { return std::to_string(v) + "%"; }
std::string Oct(int v) { char b[16]; std::snprintf(b, sizeof b, "%s%d", v > 0 ? "+" : (v < 0 ? "\xE2\x88\x92" : ""), std::abs(v)); return b; }

void Card(IGraphics& g, const IRECT& r, const IColor& fill = kWhite) {
  g.FillRoundRect(fill, r, 8.f);
  g.DrawRoundRect(kCardLine, r.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
}

void Chip(IGraphics& g, const IRECT& r, const std::string& s, bool on, float size = 15.f) {
  g.FillRoundRect(on ? kRed : kWhite, r, 6.f);
  g.DrawRoundRect(on ? kRedDark : kCardLine, r.GetPadded(-0.75f), 6.f, nullptr, 1.5f);
  g.DrawText(Fit(g, Txt(g, size, on ? kWhite : kInk, on ? kBold : kSemi), s.c_str(), r.W() - 8), s.c_str(), r);
}

// a slider row: label, value, a track; one handle, two (a range), or from the middle (bipolar)
void SliderRow(IGraphics& g, const IRECT& r, const std::string& name, const std::string& value, float a, float b, bool range, bool dim = false) {
  Label(g, name, IRECT(r.L, r.T, r.R - 150, r.T + 22), 15.f, dim ? kInkOff : kInkSoft, kSemi);
  g.DrawText(Txt(g, 15.f, dim ? kInkOff : kInk, kBold, EAlign::Far), value.c_str(), IRECT(r.R - 200, r.T, r.R, r.T + 22));
  const IRECT tr(r.L, r.T + 27, r.R, r.T + 33);
  g.FillRoundRect(kTrackBar, tr, 3.f);
  if (dim) return;
  const float x0 = tr.L + a * tr.W(), x1 = tr.L + b * tr.W();
  g.FillRoundRect(kRed, IRECT(std::min(x0, x1), tr.T, std::max(std::max(x0, x1), std::min(x0, x1) + 3.f), tr.B), 3.f);
  if (range) { g.FillCircle(kRed, x0, tr.MH(), 6.f); g.FillCircle(kRed, x1, tr.MH(), 6.f); }
}

// ---------------------------------------------------------------- arp panel (left)

class ArpPanel : public IControl {
public:
  ArpPanel(OddArpPlugin& p) : IControl(IRECT(kArpL, kPanelT, kArpR, kPanelB)), mP(p) {}
  void Draw(IGraphics& g) override {
    Card(g, mRECT, kCard);
    Label(g, "ARP", IRECT(mRECT.L + 20, mRECT.T + 12, mRECT.R, mRECT.T + 34), 14.f, kInkDim, kBold);
    const Settings& s = mP.Set();
    for (int m = 0; m < oarp::kNumModes; m++) Chip(g, ModeRect(m), oarp::ModeName(m), s.mode == m);
    const auto cells = Cells();
    for (size_t k = 0; k < cells.size(); k++) {
      const IRECT c = CellRect((int)k);
      const bool toggle = k == 6 || k == 8;
      const bool on = (k == 6 && s.hold) || (k == 8 && s.retrigger);
      g.FillRoundRect(toggle && on ? kRed : kWhite, c, 6.f);
      g.DrawRoundRect(toggle && on ? kRedDark : kCardLine, c.GetPadded(-0.75f), 6.f, nullptr, 1.f);
      Label(g, cells[k].first, IRECT(c.L + 10, c.T + 6, c.R - 8, c.T + 26), 13.f, toggle && on ? kWhite : kInkDim, kSemi);
      Label(g, cells[k].second, IRECT(c.L + 10, c.T + 26, c.R - 8, c.B - 6), 18.f, toggle && on ? kWhite : kInk, kBold);
    }
  }
  bool IsDirty() override { if (mP.mRev != mRev) { mRev = mP.mRev; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float x, float y, const IMouseMod&) override {
    for (int m = 0; m < oarp::kNumModes; m++) if (ModeRect(m).Contains(x, y)) { mP.Edit([m](Settings& s) { s.mode = (uint8_t)m; }); return; }
    for (int k = 0; k < 9; k++) {
      if (!CellRect(k).Contains(x, y)) continue;
      if (k == 6) { mP.Edit([](Settings& s) { s.hold = !s.hold; }); return; }
      if (k == 8) { mP.Edit([](Settings& s) { s.retrigger = !s.retrigger; }); return; }
      const Settings& s = mP.Set();
      mMenu.Clear(); mCell = k;
      auto item = [&](const std::string& t, bool on) { auto* it = mMenu.AddItem(t.c_str()); if (on) it->SetChecked(true); };
      switch (k) {
      case 0: for (int r = 0; r < oarp::kNumRates; r++) item(oarp::RateName(r), s.rate == r); break;
      case 1: for (int o = 1; o <= 4; o++) item(std::to_string(o) + (o == 1 ? " octave" : " octaves"), s.octaves == o); break;
      case 2: for (int o = 0; o < 3; o++) item(kOctOrderNames[o], s.octaveOrder == o); break;
      case 3: for (int v = 5; v <= 100; v += 5) item(Pct(v), s.gate == v); break;
      case 4: for (int v = 50; v <= 75; v++) item(Pct(v), s.swing == v); break;
      case 5: item("As played", s.fixedVelocity == 0); for (int v : { 40, 60, 80, 100, 127 }) item("Fixed " + std::to_string(v), s.fixedVelocity == v); break;
      case 7: item("Same as the notes in", s.channel == 0); for (int c = 1; c <= 16; c++) item("Channel " + std::to_string(c), s.channel == c); break;
      }
      GetUI()->CreatePopupMenu(*this, mMenu, CellRect(k));
      return;
    }
  }
  void OnPopupMenuSelection(IPopupMenu* menu, int) override {
    if (!menu || menu->GetChosenItemIdx() < 0) return;
    const int i = menu->GetChosenItemIdx();
    switch (mCell) {
    case 0: mP.Edit([i](Settings& s) { s.rate = (uint8_t)i; }); break;
    case 1: mP.Edit([i](Settings& s) { s.octaves = (uint8_t)(i + 1); }); break;
    case 2: mP.Edit([i](Settings& s) { s.octaveOrder = (uint8_t)i; }); break;
    case 3: mP.Edit([i](Settings& s) { s.gate = (uint8_t)(5 + i * 5); }); break;
    case 4: mP.Edit([i](Settings& s) { s.swing = (uint8_t)(50 + i); }); break;
    case 5: { static const int v[6] = { 0, 40, 60, 80, 100, 127 }; mP.Edit([i](Settings& s) { s.fixedVelocity = (uint8_t)v[std::clamp(i, 0, 5)]; }); break; }
    case 7: mP.Edit([i](Settings& s) { s.channel = (uint8_t)i; }); break;
    }
  }
private:
  std::vector<std::pair<std::string, std::string>> Cells() const {
    const Settings& s = mP.Set();
    return { { "Rate", oarp::RateName(s.rate) }, { "Octaves", std::to_string(s.octaves) }, { "Octave order", kOctOrderNames[std::min<int>(s.octaveOrder, 2)] },
             { "Gate", Pct(s.gate) }, { "Swing", Pct(s.swing) }, { "Velocity", s.fixedVelocity ? "Fixed " + std::to_string(s.fixedVelocity) : "As played" },
             { "Hold", s.hold ? "On" : "Off" }, { "MIDI channel", s.channel ? std::to_string(s.channel) : "Same as in" }, { "Retrigger", s.retrigger ? "New chord" : "Free" } };
  }
  IRECT ModeRect(int m) const { const float w = (mRECT.W() - 40 - 3 * 6) / 4; const int c = m % 4, r = m / 4;
    return IRECT(mRECT.L + 20 + c * (w + 6), mRECT.T + 44 + r * 44, mRECT.L + 20 + c * (w + 6) + w, mRECT.T + 44 + r * 44 + 38); }
  IRECT CellRect(int k) const { const float w = (mRECT.W() - 40 - 2 * 8) / 3; const int c = k % 3, r = k / 3;
    return IRECT(mRECT.L + 20 + c * (w + 8), mRECT.T + 186 + r * 70, mRECT.L + 20 + c * (w + 8) + w, mRECT.T + 186 + r * 70 + 62); }
  OddArpPlugin& mP; int mRev = -1, mCell = -1; IPopupMenu mMenu;
};

// ---------------------------------------------------------------- chance panel (right)

struct Knob { const char* name; int lo, hi; bool range; int group; };

class ChancePanel : public IControl {
public:
  ChancePanel(OddArpPlugin& p) : IControl(IRECT(kChanceL, kPanelT, kChanceR, kPanelB)), mP(p) {}
  void Draw(IGraphics& g) override {
    Card(g, mRECT, kCard);
    Label(g, "CHANCE", IRECT(mRECT.L + 20, mRECT.T + 12, mRECT.L + 120, mRECT.T + 34), 14.f, kInkDim, kBold);
    const Settings& s = mP.Set();
    Label(g, "Chance from", IRECT(SourceRect(0).L - 110, mRECT.T + 12, SourceRect(0).L - 8, mRECT.T + 40), 14.f, kInkDim, kSemi);
    for (int k = 0; k < 3; k++) Chip(g, SourceRect(k), kSourceNames[k], s.source == k, 14.f);
    const bool off = s.source == oarp::kLanes;
    static const char* const titles[4] = { "Note", "Octave jump", "Ratchet", "Gate" };
    for (int c = 0; c < 4; c++) {
      const IRECT r = CardRect(c);
      Card(g, r);
      const IRECT d = DiceRect(c);
      g.DrawRoundRect(kLine, d.GetPadded(-0.75f), 6.f, nullptr, 1.5f);
      DrawDice(g, d.GetPadded(-7.f), kRed);
      Label(g, titles[c], IRECT(d.R + 10, r.T + 10, r.R - 16, r.T + 42), 18.f, kInk, kBold);
      if (off) Label(g, "(lanes only)", IRECT(r.R - 140, r.T + 10, r.R - 16, r.T + 42), 13.f, kInkOff, kSemi);
    }
    for (int k = 0; k < kNumRows; k++) {
      const Row rw = RowFor(k);
      if (k == kType) {   // a choice, not a slider: click it to step through
        const IRECT r = RowRect(k);
        Label(g, rw.name, IRECT(r.L, r.T, r.R - 150, r.T + 22), 15.f, kInkSoft, kSemi);
        const IRECT chip(r.R - 110, r.T - 2, r.R, r.T + 26);
        g.FillRoundRect(kCard, chip, 6.f);
        g.DrawRoundRect(kLine, chip.GetPadded(-0.75f), 6.f, nullptr, 1.f);
        g.DrawText(Txt(g, 15.f, kInk, kBold), rw.text.c_str(), chip);
        continue;
      }
      SliderRow(g, RowRect(k), rw.name, rw.text, rw.a, rw.b, rw.range, off && rw.chance);
    }
  }
  bool IsDirty() override { if (mP.mRev != mRev) { mRev = mP.mRev; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    mActive = -1;
    for (int k = 0; k < 3; k++) if (SourceRect(k).Contains(x, y)) { mP.Edit([k](Settings& s) { s.source = (uint8_t)k; }); return; }
    for (int c = 0; c < 4; c++) if (DiceRect(c).Contains(x, y)) { mP.RandomizeGroup(c); return; }
    for (int k = 0; k < kNumRows; k++) {
      if (!RowRect(k).GetPadded(0, 2, 0, 6).Contains(x, y)) continue;
      if (k == kType) { mP.Edit([](Settings& s) { s.ratchetType = (uint8_t)((s.ratchetType + 1) % oarp::kNumRatchetTypes); }); return; }
      mActive = k; mFirst = true;
      const Row rw = RowFor(k);
      const float f = Frac(k, x);
      mEnd = rw.range ? (std::fabs(f - rw.a) <= std::fabs(f - rw.b) ? 0 : 1) : 1;
      Drag(x, mod);
      return;
    }
  }
  void OnMouseDrag(float x, float, float, float, const IMouseMod& mod) override { if (mActive >= 0) Drag(x, mod); }

private:
  enum { kNoteChance, kVelVar, kJumpChance, kJumpRange, kRatchetChance, kRepeats, kType, kGateChance, kGateRange, kNumRows };
  struct Row { std::string name, text; float a, b; bool range, chance; };
  Row RowFor(int k) const {
    const Settings& s = mP.Set();
    auto f = [](int v, int lo, int hi) { return (float)(v - lo) / (float)(hi - lo); };
    switch (k) {
    case kNoteChance: return { "Chance a note plays", Pct(s.noteChance), 0, f(s.noteChance, 0, 100), false, true };
    case kVelVar: return { "Velocity variation", "\xC2\xB1" + std::to_string(s.velocityVar), 0, f(s.velocityVar, 0, 40), false, false };
    case kJumpChance: return { "Chance a note jumps", Pct(s.jumpChance), 0, f(s.jumpChance, 0, 100), false, true };
    case kJumpRange: return { "Jump range (octaves)", Oct(s.jumpMin) + " to " + Oct(s.jumpMax), f(s.jumpMin, -3, 3), f(s.jumpMax, -3, 3), true, false };
    case kRatchetChance: return { "Chance a note ratchets", Pct(s.ratchetChance), 0, f(s.ratchetChance, 0, 100), false, true };
    case kRepeats: return { "Repeats (a new count each time)", std::to_string(s.repMin) + " \xE2\x80\x93 " + std::to_string(s.repMax), f(s.repMin, 2, 8), f(s.repMax, 2, 8), true, false };
    case kType: return { "Type", kTypeNames[std::min<int>(s.ratchetType, 3)], 0, 0, false, false };
    case kGateChance: return { "Chance the gate changes", Pct(s.gateChance), 0, f(s.gateChance, 0, 100), false, true };
    default: return { "Gate range", Pct(s.gateMin) + " \xE2\x80\x93 " + Pct(s.gateMax), f(s.gateMin, 5, 100), f(s.gateMax, 5, 100), true, false };
    }
  }
  float Frac(int k, float x) const { const IRECT r = RowRect(k); return std::clamp((x - r.L) / r.W(), 0.f, 1.f); }
  void Drag(float x, const IMouseMod&) {
    const float f = Frac(mActive, x);
    const int k = mActive, end = mEnd;
    auto val = [f](int lo, int hi) { return lo + (int)std::lround(f * (hi - lo)); };
    mP.Edit([=](Settings& s) {
      switch (k) {
      case kNoteChance: s.noteChance = (uint8_t)val(0, 100); break;
      case kVelVar: s.velocityVar = (uint8_t)val(0, 40); break;
      case kJumpChance: s.jumpChance = (uint8_t)val(0, 100); break;
      case kJumpRange: { const int v = val(-3, 3); if (end == 0) s.jumpMin = (int8_t)std::min(v, (int)s.jumpMax); else s.jumpMax = (int8_t)std::max(v, (int)s.jumpMin); break; }
      case kRatchetChance: s.ratchetChance = (uint8_t)val(0, 100); break;
      case kRepeats: { const int v = val(2, 8); if (end == 0) s.repMin = (uint8_t)std::min(v, (int)s.repMax); else s.repMax = (uint8_t)std::max(v, (int)s.repMin); break; }
      case kGateChance: s.gateChance = (uint8_t)val(0, 100); break;
      case kGateRange: { const int v = val(5, 100); if (end == 0) s.gateMin = (uint8_t)std::min(v, (int)s.gateMax); else s.gateMax = (uint8_t)std::max(v, (int)s.gateMin); break; }
      }
    }, mFirst);
    mFirst = false;
  }
  IRECT SourceRect(int k) const { const float w = 130, x0 = mRECT.R - 20 - 220 - 12 - 3 * w - 8; return IRECT(x0 + k * (w + 4), mRECT.T + 12, x0 + k * (w + 4) + w, mRECT.T + 44); }
  IRECT CardRect(int c) const { const float w = (mRECT.W() - 40 - 12) / 2; const int col = c % 2, row = c / 2;
    return IRECT(mRECT.L + 20 + col * (w + 12), mRECT.T + 58 + row * 182, mRECT.L + 20 + col * (w + 12) + w, mRECT.T + 58 + row * 182 + 172); }
  IRECT DiceRect(int c) const { const IRECT r = CardRect(c); return IRECT(r.L + 14, r.T + 10, r.L + 46, r.T + 42); }
  IRECT RowRect(int k) const {
    static const int card[kNumRows] = { 0, 0, 1, 1, 2, 2, 2, 3, 3 };
    static const int line[kNumRows] = { 0, 1, 0, 1, 0, 1, 2, 0, 1 };
    const IRECT r = CardRect(card[k]);
    const float t = r.T + 54 + line[k] * 38;
    return IRECT(r.L + 16, t, r.R - 16, t + 34);
  }
  OddArpPlugin& mP; int mRev = -1, mActive = -1, mEnd = 1; bool mFirst = true;
};

// ---------------------------------------------------------------- notes in

class NotesStrip : public IControl {
public:
  NotesStrip(OddArpPlugin& p) : IControl(IRECT(kPad, kNotesT, 1600 - kPad, kNotesB)), mP(p) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override {
    Card(g, mRECT, kCard);
    Label(g, "NOTES IN", IRECT(mRECT.L + 20, mRECT.T, mRECT.L + 130, mRECT.B), 14.f, kInkDim, kBold);
    oarp::Held h[oarp::kMaxHeld];
    const int n = mP.HeldNotes(h, oarp::kMaxHeld);
    bool held[128] = {};
    for (int i = 0; i < n; i++) held[h[i].note] = true;
    // C1..B5 as a strip of keys
    const float x0 = mRECT.L + 140, top = mRECT.T + 10, w = 12;
    float x = x0;
    for (int note = 36; note < 96; note++) {
      const int pc = note % 12;
      const bool black = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
      const IRECT k(x, top, x + w - 2, top + (black ? 26 : 40));
      g.FillRoundRect(held[note] ? kRed : (black ? kInkSoft : kWhite), k, 2.f);
      if (!black && !held[note]) g.DrawRoundRect(kLine, k, 2.f, nullptr, 1.f);
      x += w;
    }
    std::string text;
    if (n == 0) text = "Play or hold some notes";
    else {
      int seq[oarp::kMaxSeq], chord = 1;
      const int len = oarp::Sequence(mP.Set(), h, n, seq, &chord);
      text = "Plays:  ";
      for (int i = 0; i < std::min(len, 12); i++) { if (i) text += (mP.Set().mode == oarp::kChord && i % chord) ? "+" : " \xC2\xB7 "; text += NoteName(seq[i]); }
      if (len > 12) text += " \xE2\x80\xA6";
    }
    Label(g, text, IRECT(x + 20, mRECT.T, mRECT.R - 20, mRECT.B), 16.f, kInk, kBold);
  }
  bool IsDirty() override {
    oarp::Held h[oarp::kMaxHeld];
    const int n = mP.HeldNotes(h, oarp::kMaxHeld);
    std::string k = std::to_string(mP.mRev) + ":";
    for (int i = 0; i < n; i++) k += std::to_string(h[i].note) + ",";
    if (k != mKey) { mKey = k; return true; }
    return IControl::IsDirty();
  }
private:
  OddArpPlugin& mP; std::string mKey;
};

// ---------------------------------------------------------------- lanes

struct LaneDef { const char* name; int lane; int lo, hi; int kind; IColor color; };   // kind 0 value, 1 range, 2 bipolar
std::vector<LaneDef> LanesFor(int tab) {
  switch (tab) {
  case 0: return { { "Note chance", oarp::kLNote, 0, 100, 0, kRed } };
  case 1: return { { "Octave", oarp::kLOctave, -2, 2, 2, kBarValue }, { "Jump chance", oarp::kLJump, 0, 100, 0, kRed } };
  case 2: return { { "Ratchet chance", oarp::kLRatchet, 0, 100, 0, kRed }, { "Repeats", oarp::kLRepeats, 2, 8, 1, kBarRange } };
  case 3: return { { "Gate length", oarp::kLGate, 5, 100, 0, kBarValue }, { "Gate chance", oarp::kLGateChance, 0, 100, 0, kRed } };
  default: return { { "Velocity", oarp::kLVelocity, 10, 100, 0, kBarValue } };
  }
}
int Get(const LaneStep& L, int lane, int end = 1) {
  switch (lane) {
  case oarp::kLNote: return L.note; case oarp::kLOctave: return L.octave; case oarp::kLJump: return L.jump;
  case oarp::kLRatchet: return L.ratchet; case oarp::kLRepeats: return end == 0 ? L.repMin : L.repMax;
  case oarp::kLGate: return L.gate; case oarp::kLGateChance: return L.gateChance; default: return L.velocity;
  }
}
void Put(LaneStep& L, int lane, int v, int end = 1) {
  switch (lane) {
  case oarp::kLNote: L.note = (uint8_t)v; break; case oarp::kLOctave: L.octave = (int8_t)v; break; case oarp::kLJump: L.jump = (uint8_t)v; break;
  case oarp::kLRatchet: L.ratchet = (uint8_t)v; break;
  case oarp::kLRepeats: if (end == 0) L.repMin = (uint8_t)std::min<int>(v, L.repMax); else L.repMax = (uint8_t)std::max<int>(v, L.repMin); break;
  case oarp::kLGate: L.gate = (uint8_t)v; break; case oarp::kLGateChance: L.gateChance = (uint8_t)v; break; default: L.velocity = (uint8_t)v; break;
  }
}
std::string Sub(int lane, int source) {
  if (lane == oarp::kLOctave) return "fixed shift per step";
  if (lane == oarp::kLRepeats) return "range per step";
  if (lane == oarp::kLGate) return "% of a step";
  if (lane == oarp::kLVelocity) return "% of the played velocity";
  if (source == oarp::kKnobs) return "not used: Knobs only";
  static const char* const knob[] = { "Note", "", "Octave jump", "Ratchet", "", "", "Gate" };
  if (source == oarp::kLanes) return "the chance itself";
  return std::string("\xC3\x97 the ") + knob[lane] + " knob";
}

class Lanes : public IControl {
public:
  Lanes(OddArpPlugin& p) : IControl(IRECT(kPad, kLanesT, kGridR, kLanesT + 2 * kLaneH)), mP(p) {}
  void Draw(IGraphics& g) override {
    const Settings& s = mP.Set();
    const auto lanes = LanesFor(mP.mTab);
    const int steps = std::clamp<int>(s.laneSteps, 1, oarp::kLaneSteps);
    const int playing = mP.LaneStep();
    for (size_t r = 0; r < lanes.size(); r++) {
      const LaneDef& d = lanes[r];
      const float y0 = kLanesT + r * kLaneH;
      const bool muted = (s.laneMute >> d.lane) & 1;
      const bool unused = s.source == oarp::kKnobs;
      const IRECT mr = MuteRect((int)r), dr = DiceRect((int)r);
      g.FillRoundRect(muted ? kInk : kWhite, mr, 8.f);
      g.DrawRoundRect(muted ? kInk : kLine, mr.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
      g.DrawText(Txt(g, 16.f, muted ? kWhite : kInkSoft, kBold), "M", mr);
      g.FillRoundRect(kWhite, dr, 8.f);
      g.DrawRoundRect(kLine, dr.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
      DrawDice(g, dr.GetPadded(-11.f), kRed);
      Label(g, d.name, IRECT(dr.R + 12, y0 + 40, kHeadR, y0 + 62), 17.f, kInk, kBold);
      Label(g, Sub(d.lane, s.source), IRECT(dr.R + 12, y0 + 62, kHeadR, y0 + 82), 14.f, kInkDim, kRegular);
      for (int j = 0; j < 16; j++) {
        const int i = mP.mPage * 16 + j;
        const LaneStep& L = s.lanes[i];
        const bool in = i < steps;
        const float bottom = y0 + kBottom, x = CellX(j) + 5;
        IColor c = d.color;
        if (!in) c = kOut;
        else if (muted || unused) c.A = 70;
        float a, b;
        if (d.kind == 1) { a = (float)(Get(L, d.lane, 0) - d.lo) / (d.hi - d.lo); b = (float)(Get(L, d.lane, 1) - d.lo) / (d.hi - d.lo); }
        else if (d.kind == 2) { a = 0.5f; b = (float)(Get(L, d.lane) - d.lo) / (d.hi - d.lo); }
        else { a = 0.f; b = (float)(Get(L, d.lane) - d.lo) / (d.hi - d.lo); }
        const float ya = bottom - std::min(a, b) * kMax, yb = bottom - std::max(a, b) * kMax;
        g.FillRoundRect(kTrackBar, IRECT(x, bottom - kMax, x + kCellW - 10, bottom), 3.f);
        g.FillRoundRect(c, IRECT(x, std::min(yb, ya - 4.f), x + kCellW - 10, ya), 3.f);
        if (d.kind == 2) g.FillRect(kInkDim, IRECT(x - 2, bottom - kMax / 2 - 1, x + kCellW - 8, bottom - kMax / 2 + 1));
        if (i == playing && in) g.DrawRoundRect(kInk, IRECT(x - 3, bottom - kMax - 3, x + kCellW - 7, bottom + 3), 4.f, nullptr, 2.f);
        if (in) {
          std::string t;
          if (d.kind == 1) t = std::to_string(Get(L, d.lane, 0)) + "\xE2\x80\x93" + std::to_string(Get(L, d.lane, 1));
          else if (d.kind == 2) t = Oct(Get(L, d.lane));
          else t = std::to_string(Get(L, d.lane));
          g.DrawText(Fit(g, Txt(g, 14.f, kInkSoft, kSemi), t.c_str(), kCellW), t.c_str(), IRECT(CellX(j), bottom + 3, CellX(j) + kCellW, bottom + 23));
        }
      }
    }
  }
  bool IsDirty() override {
    const std::string k = std::to_string(mP.mRev) + "/" + std::to_string(mP.mTab) + "/" + std::to_string(mP.mPage) + "/" + std::to_string(mP.LaneStep());
    if (k != mKey) { mKey = k; return true; }
    return IControl::IsDirty();
  }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    const auto lanes = LanesFor(mP.mTab);
    mRow = -1;
    for (size_t r = 0; r < lanes.size(); r++) {
      const int lane = lanes[r].lane;
      if (MuteRect((int)r).Contains(x, y)) { mP.Edit([lane](Settings& s) { s.laneMute ^= (uint16_t)(1u << lane); }); return; }
      if (DiceRect((int)r).Contains(x, y)) { mP.RandomizeLane(lane); return; }
      const float y0 = kLanesT + r * kLaneH;
      if (y >= y0 && y < y0 + kLaneH && x >= kGridL - 4) { mRow = (int)r; break; }
    }
    if (mRow < 0) return;
    mFirst = true;
    const LaneDef d = lanes[mRow];
    mEnd = 1;
    if (d.kind == 1) {   // a range: move the nearer end
      const int j = ColAt(x);
      if (j >= 0) {
        const LaneStep& L = mP.Set().lanes[mP.mPage * 16 + j];
        const float v = ValueAt(d, y);
        mEnd = std::fabs(v - Get(L, d.lane, 0)) < std::fabs(v - Get(L, d.lane, 1)) ? 0 : 1;
      }
    }
    Paint(x, y, mod);
  }
  void OnMouseDrag(float x, float y, float, float, const IMouseMod& mod) override { if (mRow >= 0) Paint(x, y, mod); }
private:
  static constexpr float kMax = 84.f, kBottom = 112.f;
  static IRECT MuteRect(int r) { const float y0 = kLanesT + r * kLaneH; return IRECT(kPad, y0 + 40, kPad + 40, y0 + 84); }
  static IRECT DiceRect(int r) { const float y0 = kLanesT + r * kLaneH; return IRECT(kPad + 46, y0 + 40, kPad + 90, y0 + 84); }
  float ValueAt(const LaneDef& d, float y) const {
    const float y0 = kLanesT + mRow * kLaneH, bottom = y0 + kBottom;
    return d.lo + std::clamp((bottom - y) / kMax, 0.f, 1.f) * (d.hi - d.lo);
  }
  void Paint(float x, float y, const IMouseMod& mod) {
    const auto lanes = LanesFor(mP.mTab);
    if (mRow >= (int)lanes.size()) return;
    const LaneDef d = lanes[mRow];
    const int j = ColAt(x);
    if (j < 0) return;
    const int v = (int)std::lround(ValueAt(d, y));
    const int i = mP.mPage * 16 + j, end = mEnd;
    const bool all = mod.A;
    mP.Edit([=](Settings& s) {
      s.laneMute &= (uint16_t)~(1u << d.lane);   // drawing in a lane turns it on
      if (all) { for (int k = 0; k < oarp::kLaneSteps; k++) Put(s.lanes[k], d.lane, v, end); }
      else Put(s.lanes[i], d.lane, v, end);
    }, mFirst);
    mFirst = false;
  }
  OddArpPlugin& mP; std::string mKey; int mRow = -1, mEnd = 1; bool mFirst = true;
};

} // namespace

// ---------------------------------------------------------------- build

void BuildUI(IGraphics* g, OddArpPlugin& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);

  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, PLUG_HEIGHT), [](IGraphics& gr, const IRECT& r) {
    gr.FillRect(kBg, r);
    const IRECT h = r.GetFromTop(kHeaderH);
    gr.PathRect(h);
    gr.PathFill(IPattern::CreateLinearGradient(h, EDirection::Vertical, { { kHeadTop, 0.f }, { kHeadBot, 1.f } }));
    gr.DrawLine(kLine, 0, kHeaderH, r.R, kHeaderH, nullptr, 1.5f);
    gr.FillCircle(kRed, kPad + 10, kHeaderH / 2, 9);
    IRECT b; const IText odd = Txt(gr, 30.f, kInk, kBold, EAlign::Near);
    const float w = gr.MeasureText(odd, "Odd|", b) - gr.MeasureText(odd, "|", b);
    gr.DrawText(odd, "Odd", IRECT(kPad + 28, 0, kPad + 200, kHeaderH));
    gr.DrawText(Txt(gr, 30.f, kRed, kBold, EAlign::Near), "Arp", IRECT(kPad + 28 + w, 0, kPad + 260, kHeaderH));
    Label(gr, "LANES", IRECT(kPad, kTabsT, kHeadR, kTabsB), 14.f, kInkDim, kBold);
    gr.DrawLine(kLine, kGridL, kTabsB, kGridR, kTabsB, nullptr, 1.5f);
  }));

  const float hT = 20, hB = 60;
  float hx = 240;
  auto hdr = [&](float w, std::function<std::string()> label, std::function<void(IControl*)> act, std::function<bool()> on = nullptr, float gap = 6) {
    auto* b = new Btn(IRECT(hx, hT, hx + w, hB), std::move(label), std::move(act), std::move(on));
    hx += w + gap;
    g->AttachControl(b);
    return b;
  };
  hdr(70, L("Undo"), [&p](IControl*) { p.Undo(); })->Enabled([&p]() { return p.CanUndo(); });
  hdr(82, L("Freeze"), [&p](IControl*) { p.Freeze(); p.Touch(); })->SetTooltip("Remember the settings as they are now");
  hdr(82, L("Revert"), [&p](IControl*) { p.Revert(); }, nullptr, 24)->Enabled([&p]() { return p.HasFrozen(); });
  hdr(96, L("Capture"), [&p](IControl*) { p.ToggleCapture(); }, [&p]() { return p.Set().capture != 0; }, 2)
    ->SetTooltip("Capture: keep looping the last notes you heard (how many: the menu next to it). Click again to let go.");
  hdr(56, [&p]() { return std::to_string(p.Set().captureLen); }, nullptr)
    ->Menu([&p](IPopupMenu& m) { for (int n : { 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32 }) { auto* it = m.AddItem((std::to_string(n) + " notes").c_str()); if (n == p.Set().captureLen) it->SetChecked(true); } },
           [&p](int i) { static const int k[11] = { 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32 }; const int n = k[std::clamp(i, 0, 10)]; p.Edit([n](Settings& s) { s.captureLen = (uint8_t)n; }, false); });
  hdr(100, [&p]() { return "Slip " + std::to_string(p.Set().slip) + "%"; }, nullptr, nullptr, 24)
    ->Menu([&p](IPopupMenu& m) { for (int v = 0; v <= 50; v += 5) { auto* it = m.AddItem((std::to_string(v) + "%").c_str()); if (v == p.Set().slip) it->SetChecked(true); } },
           [&p](int i) { const int v = i * 5; p.Edit([v](Settings& s) { s.slip = (uint8_t)v; }, false); })
    ->SetTooltip("Slip: each time round, the chance a captured note plays fresh dice, so the loop drifts");
  hdr(72, L("Seed"), [&p](IControl*) { p.Edit([](Settings& s) { s.seedLocked = !s.seedLocked; }, false); }, [&p]() { return p.Set().seedLocked != 0; }, 4)
    ->SetTooltip("Seed lock: every pass plays the same rolls (and Drag MIDI exports exactly those)");
  hdr(50, L(""), [&p](IControl*) { p.NewRoll(); }, nullptr, 24)->Dice()->SetTooltip("New roll: a new set of dice rolls. Your settings don't change.");
  hdr(90, [&p]() { for (int i = 0; i < 4; i++) if (std::fabs(p.Scale() - kScales[i]) < 0.01f) return std::string(kScaleNames[i]); return std::string("Size"); }, nullptr, nullptr, 16)
    ->Menu([&p](IPopupMenu& m) { for (int i = 0; i < 4; i++) { auto* it = m.AddItem(kScaleNames[i]); if (std::fabs(p.Scale() - kScales[i]) < 0.01f) it->SetChecked(true); } },
           [&p](int i) { p.SetScale(kScales[i]); })->SetTooltip("Window size");
  auto* drag = new Btn(IRECT(1572 - 96 - 150, hT, 1572 - 96, hB), L("Drag MIDI"), nullptr, nullptr, Btn::kRedBtn);
  drag->Down([&p](IControl* c, const IMouseMod&) {
    const std::string path = p.TempMidiPath();
    if (p.WriteMidiFile(path.c_str())) c->GetUI()->InitiateExternalFileDragDrop(path.c_str(), c->GetRECT());
  });
  drag->SetTooltip("Drag the arp of the last notes you played into your DAW as a MIDI clip (nothing played yet: a C chord)");
  g->AttachControl(drag);
  g->AttachControl((new Btn(IRECT(1572 - 92, hT, 1572, hB), [&p]() { return std::to_string(p.mExportBars) + " bars"; }, nullptr, nullptr, Btn::kRedBtn))
    ->Menu([&p](IPopupMenu& m) { for (int b : { 1, 2, 4, 8, 16 }) { auto* it = m.AddItem((std::to_string(b) + " bars").c_str()); if (b == p.mExportBars) it->SetChecked(true); } },
           [&p](int i) { static const int k[5] = { 1, 2, 4, 8, 16 }; p.mExportBars = k[std::clamp(i, 0, 4)]; p.Touch(); }));

  g->AttachControl(new ArpPanel(p));
  g->AttachControl(new ChancePanel(p));
  g->AttachControl((new Btn(IRECT(kChanceR - 20 - 220, kPanelT + 12, kChanceR - 20, kPanelT + 44),
    [&p]() { return "Dice amount: " + std::to_string((int)std::lround(p.mAmount * 100)) + "%"; }, nullptr))
    ->Menu([&p](IPopupMenu& m) { for (int a = 10; a <= 100; a += 10) { auto* it = m.AddItem((std::to_string(a) + "%").c_str()); if (std::lround(p.mAmount * 100) == a) it->SetChecked(true); } },
           [&p](int i) { p.mAmount = (i + 1) / 10.0; p.Touch(); }));
  g->AttachControl(new NotesStrip(p));

  // lanes: tabs, steps, page, reset
  static const char* const kTabNames[5] = { "Note chance", "Octave", "Ratchet", "Gate", "Velocity" };
  for (int t = 0; t < 5; t++) {
    const float x = kGridL + t * 132;
    g->AttachControl(new Btn(IRECT(x, kTabsT, x + 128, kTabsB), L(kTabNames[t]), [&p, t](IControl*) { p.mTab = t; p.Touch(); }, [&p, t]() { return p.mTab == t; }, Btn::kTab, 17.f));
  }
  const float rx = kGridR + 24;
  g->AttachControl((new Btn(IRECT(rx, kTabsT + 4, rx + 118, kTabsB - 4), [&p]() { return std::to_string(p.Set().laneSteps) + " steps"; }, nullptr))
    ->Menu([&p](IPopupMenu& m) { for (int n = 1; n <= oarp::kLaneSteps; n++) { auto* it = m.AddItem((std::to_string(n) + " steps").c_str()); if (n == p.Set().laneSteps) it->SetChecked(true); } },
           [&p](int i) { p.Edit([i](Settings& s) { s.laneSteps = (uint8_t)(i + 1); }); if (i + 1 <= 16) { p.mPage = 0; p.Touch(); } })
    ->SetTooltip("How many steps the lanes have before they repeat (separate from how many notes you hold)"));
  for (int pg = 0; pg < 2; pg++)
    g->AttachControl((new Btn(IRECT(rx + 124 + pg * 68, kTabsT + 4, rx + 124 + pg * 68 + 64, kTabsB - 4), L(pg ? "17\xE2\x80\x93" "32" : "1\xE2\x80\x93" "16"),
      [&p, pg](IControl*) { p.mPage = pg; p.Touch(); }, [&p, pg]() { return p.mPage == pg; }))
      ->Enabled([&p, pg]() { return pg == 0 || p.Set().laneSteps > 16; }));
  g->AttachControl(new Btn(IRECT(rx + 266, kTabsT + 4, 1572, kTabsB - 4), L("Reset lanes"), [&p](IControl*) { p.ResetLanes(); }));
  g->AttachControl(new Lanes(p));
  // beside the lanes: what they do with the knobs (short lines: text doesn't wrap)
  g->AttachControl(new DrawFn(IRECT(kGridR + 24, kLanesT + 24, 1572, kLanesT + 2 * kLaneH), [&p](IGraphics& gr, const IRECT& r) {
    const int src = p.Set().source;
    std::vector<const char*> lines;
    if (src == oarp::kBoth) lines = { "Knobs + lanes:", "each step's bar scales its knob.", "", "A lane at 100% (or muted):", "the knob works alone.", "", "A knob at 100%:", "the bars are the chances." };
    else if (src == oarp::kKnobs) lines = { "Knobs only:", "the lanes are ignored;", "every note rolls the", "knobs' dice." };
    else lines = { "Lanes only:", "each step's bar is", "the chance itself.", "", "Muted note chance:", "every note plays.", "Other muted lanes: off." };
    float y = r.T;
    for (const char* l : lines) { gr.DrawText(Txt(gr, 15.f, kInkDim, *l && l[std::strlen(l) - 1] == ':' ? kBold : kRegular, EAlign::Near), l, IRECT(r.L, y, r.R, y + 22)); y += 24; }
  }, [&p]() { return std::to_string(p.Set().source); }));
}

}} // namespace oddarp::ui
