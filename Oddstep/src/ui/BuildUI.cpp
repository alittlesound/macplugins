// Oddstep - the editor (layout from the approved mockup, "Probability Sequencer – UI Mockup", at 4/3 scale)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "../Oddstep.h"
#include <cstdio>
#include <string>
#include <vector>

namespace oddplug { namespace ui {

using odd::Pattern;
using odd::Step;
using odd::Track;

namespace {

// ---------------------------------------------------------------- layout

constexpr float kPad = 28;
constexpr float kHeaderH = 80;
constexpr float kHeadL = kPad, kHeadR = 294;           // track header column
constexpr float kCellW = 46, kCellPitch = 51, kBeatGap = 10;
constexpr float kGridL = 312;
constexpr float kPageRowT = 100, kPageRowB = 140;
#if ODD_SINGLE
constexpr int kRows = 4;                                // the one track's 64 steps, 16 to a row
constexpr float kRowT = 156, kRowH = 76, kRowPitch = 88;
#else
constexpr int kRows = odd::kTracks;                     // one row per track
constexpr float kRowT = 156, kRowH = 48, kRowPitch = 55;
#endif
#if ODD_SINGLE
constexpr float kTabsT = 540, kTabsB = 584;
constexpr float kLanesT = 604, kLaneH = 120;
#else
constexpr float kTabsT = 612, kTabsB = 656;
constexpr float kLanesT = 672, kLaneH = 112;
#endif
constexpr float kInspL = 1180, kInspR = 1600 - kPad, kInspT = 100, kInspB = 1072 - kPad;

float CellX(int j) { return kGridL + j * kCellPitch + (j / 4) * kBeatGap; }
constexpr float kGridR = kGridL + 15 * kCellPitch + 3 * kBeatGap + kCellW;   // 1153
float RowY(int t) { return kRowT + t * kRowPitch; }
// which track and step a grid cell is: one row per track (the page picks the steps), or one row per page
int RowTrack(const Oddstep& p, int row) { return ODD_SINGLE ? 0 : row; }
int RowStep(const Oddstep& p, int row, int col) { return ODD_SINGLE ? row * 16 + col : p.mPage * 16 + col; }
int ColAt(float x) {
  for (int j = 0; j < 16; j++) if (x >= CellX(j) - 2 && x < CellX(j) + kCellW + 3) return j;
  return -1;
}

int TrackLen(const Pattern& p, int t) { return p.tracks[t].length ? p.tracks[t].length : p.length; }
int PagesUsed(const Pattern& p) {
  int m = p.length;
  for (int t = 0; t < odd::kTracks; t++) m = std::max(m, TrackLen(p, t));
  return (m + 15) / 16;
}

const char* const kDivNames[odd::kNumDivisions] = { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4" };
const char* const kDirNames[odd::kNumDirections] = { "Forward", "Backward", "Pendulum", "Random" };
const char* const kRatchetNames[odd::kNumRatchetTypes] = { "Even", "Accel", "Decel" };
const char* const kRootNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

std::string Pct(int v) { return std::to_string(v) + "%"; }
std::string Signed(int v, const char* unit) {
  char b[24]; std::snprintf(b, sizeof b, "%s%d%s", v > 0 ? "+" : (v < 0 ? "\xE2\x88\x92" : ""), std::abs(v), unit); return b;
}

// ---------------------------------------------------------------- what a step setting is

struct Field {
  const char* name;
  const char* sub;
  int lane;                 // Oddstep::Lane for its dice, -1 none
  int lo, hi;
  int (*get)(const Step&);
  void (*set)(Step&, int);
  std::string (*text)(const Pattern&, int track, const Step&);
  int color;                // 0 value (dark), 1 chance (red), 2 range (grey)
  bool bipolar;
};

const Field kVelocity { "Velocity", "Base value", Oddstep::kLaneVelocity, 1, 127,
  [](const Step& s) { return (int)s.velocity; }, [](Step& s, int v) { s.velocity = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return std::to_string(s.velocity); }, 0, false };
const Field kChance { "Note chance", "Chance the step plays", Oddstep::kLaneNote, 0, 100,
  [](const Step& s) { return (int)s.chance; }, [](Step& s, int v) { s.chance = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return Pct(s.chance); }, 1, false };
const Field kPitch { "Note", "Base pitch, in scale", Oddstep::kLanePitch, -14, 21,
  [](const Step& s) { return (int)s.pitch; }, [](Step& s, int v) { s.pitch = (int8_t)v; },
  [](const Pattern& p, int t, const Step& s) {
    const Track& tr = p.tracks[t];
    if (tr.drum) return NoteName(tr.baseNote) + " (fixed)";
    return NoteName(odd::DegreeToNote(tr.baseNote, p.root, odd::ScaleMask(tr.scale < 0 ? p.scale : tr.scale, p.customMask), s.pitch));
  }, 0, false };
const Field kPitchVar { "Pitch var. chance", "Chance pitch moves", Oddstep::kLanePitchVar, 0, 100,
  [](const Step& s) { return (int)s.pitchVarChance; }, [](Step& s, int v) { s.pitchVarChance = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return Pct(s.pitchVarChance); }, 1, false };
const Field kPitchRange { "Pitch range", "Max move, scale steps", Oddstep::kLanePitchRange, 1, 7,
  [](const Step& s) { return (int)s.pitchRange; }, [](Step& s, int v) { s.pitchRange = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return "\xC2\xB1" + std::to_string(s.pitchRange); }, 2, false };
const Field kGate { "Gate length", "% of step", Oddstep::kLaneGate, 5, 100,
  [](const Step& s) { return (int)s.gate; }, [](Step& s, int v) { s.gate = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return Pct(s.gate); }, 0, false };
const Field kGateVar { "Length var. chance", "Chance length changes", Oddstep::kLaneGateVar, 0, 100,
  [](const Step& s) { return (int)s.gateVarChance; }, [](Step& s, int v) { s.gateVarChance = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return Pct(s.gateVarChance); }, 1, false };
const Field kGateRange { "Length range", "Max change, %", Oddstep::kLaneGateRange, 0, 50,
  [](const Step& s) { return (int)s.gateRange; }, [](Step& s, int v) { s.gateRange = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return "\xC2\xB1" + Pct(s.gateRange); }, 2, false };
const Field kRatchet { "Ratchet repeats", "Hits per step", Oddstep::kLaneRatchet, 1, 4,
  [](const Step& s) { return (int)s.ratchet; }, [](Step& s, int v) { s.ratchet = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return std::to_string(s.ratchet) + "x"; }, 0, false };
const Field kRatchetChance { "Ratchet chance", "Chance it ratchets", Oddstep::kLaneRatchetChance, 0, 100,
  [](const Step& s) { return (int)s.ratchetChance; }, [](Step& s, int v) { s.ratchetChance = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return Pct(s.ratchetChance); }, 1, false };
const Field kRatchetVar { "Ratchet var. chance", "Chance count changes", Oddstep::kLaneRatchetVar, 0, 100,
  [](const Step& s) { return (int)s.ratchetVarChance; }, [](Step& s, int v) { s.ratchetVarChance = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return Pct(s.ratchetVarChance); }, 2, false };
const Field kRatchetType { "Ratchet type", "", -1, 0, 2,
  [](const Step& s) { return (int)s.ratchetType; }, [](Step& s, int v) { s.ratchetType = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return std::string(kRatchetNames[std::min<int>(s.ratchetType, 2)]); }, 0, false };
const Field kNudge { "Nudge (early \xE2\x80\xB9 \xE2\x80\xBA late)", "", -1, -50, 50,
  [](const Step& s) { return (int)s.nudge; }, [](Step& s, int v) { s.nudge = (int8_t)v; },
  [](const Pattern&, int, const Step& s) { return Signed(s.nudge, "%"); }, 1, true };
const Field kOn { "Step", "", -1, 0, 1,
  [](const Step& s) { return (int)s.on; }, [](Step& s, int v) { s.on = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return std::string(s.on ? "On" : "Off"); }, 1, false };
const Field kTie { "Tie to next", "", -1, 0, 1,
  [](const Step& s) { return (int)s.tie; }, [](Step& s, int v) { s.tie = (uint8_t)v; },
  [](const Pattern&, int, const Step& s) { return std::string(s.tie ? "Yes" : "No"); }, 1, false };

// the lanes under each tab (Note, Pitch, Gate length, Ratchet)
std::vector<const Field*> LanesFor(int tab) {
  switch (tab) {
  case 0: return { &kVelocity, &kChance };
  case 1: return { &kPitch, &kPitchVar, &kPitchRange };
  case 2: return { &kGate, &kGateVar, &kGateRange };
  default: return { &kRatchet, &kRatchetChance, &kRatchetVar };
  }
}
const char* LaneTitle(const Field* f) {
  if (f == &kPitchVar || f == &kGateVar) return "Variation chance";
  if (f == &kPitchRange || f == &kGateRange) return "Range";
  if (f == &kRatchet) return "Repeats";
  if (f == &kRatchetVar) return "Variation chance";
  if (f == &kGate) return "Length";
  return f->name;
}
IColor FieldColor(const Field* f) { return f->color == 1 ? kRed : (f->color == 2 ? kBarRange : kBarValue); }

int EffectiveTab(Oddstep& p) { return (p.mTab == 1 && p.Pat().tracks[p.mTrack].drum) ? 0 : p.mTab; }

// ---------------------------------------------------------------- the step grid and track headers

class Grid : public IControl {
public:
  Grid(Oddstep& p) : IControl(IRECT(kHeadL, kRowT, kGridR, RowY(kRows - 1) + kRowH)), mP(p) {}

  void Draw(IGraphics& g) override {
    const Pattern& pat = mP.Pat();
    const bool playing = mP.Playing();
    for (int row = 0; row < kRows; row++) {
      const int t = RowTrack(mP, row);
      const Track& tr = pat.tracks[t];
      const float y = RowY(row);
      const int len = TrackLen(pat, t);
#if ODD_SINGLE
      {   // row label: picks the 16 steps the lanes show
        const bool on = row == mP.mPage;
        const IRECT h(kHeadL, y, kHeadR, y + kRowH);
        g.FillRoundRect(on ? kRed : kRowBg, h, 8.f);
        g.DrawRoundRect(on ? kRedDark : kCardLine, h.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
        char lbl[32]; std::snprintf(lbl, sizeof lbl, "Steps %d\xE2\x80\x93%d", row * 16 + 1, row * 16 + 16);
        Label(g, lbl, h.GetPadded(-14.f, 0, -8.f, 0), 17.f, on ? kWhite : (row * 16 < len ? kInk : kInkOff), kBold);
      }
      const bool sel = true;
#else
      const bool sel = t == mP.mTrack;
      // header: badge, settings summary, mute
      const IRECT h(kHeadL, y, kHeadR, y + kRowH);
      g.FillRoundRect(sel ? kWhite : kRowBg, h, 8.f);
      g.DrawRoundRect(sel ? kRed : kCardLine, h.GetPadded(-0.75f), 8.f, nullptr, sel ? 2.f : 1.5f);
      const IRECT badge(h.L + 10, y + 10, h.L + 38, y + 38);
      g.FillRoundRect(sel ? kRed : kInkSoft, badge, 5.f);
      const char letter[2] = { (char)('A' + t), 0 };
      g.DrawText(Txt(g, 17.f, kWhite, kBold), letter, badge);
      char info[48];
      std::snprintf(info, sizeof info, "%s  Ch%d  %s%s", tr.drum ? "Drum" : "Mel", tr.channel, NoteName(tr.baseNote).c_str(),
                    tr.length ? (std::string("  len ") + std::to_string(len)).c_str() : "");
      Label(g, info, IRECT(h.L + 48, y, h.R - 48, y + kRowH), 15.f, tr.mute ? kInkOff : kInkSoft, kSemi);
      const IRECT m = MuteRect(t);
      g.FillRoundRect(tr.mute ? kInk : kCard, m, 5.f);
      g.DrawRoundRect(tr.mute ? kInk : kLine, m.GetPadded(-0.5f), 5.f, nullptr, 1.f);
      g.DrawText(Txt(g, 15.f, tr.mute ? kWhite : kInkSoft, kBold), "M", m);
#endif
      (void)sel;

      // steps on this page
      const int ph = playing ? mP.PlayingStep(t) : -1;
      for (int j = 0; j < 16; j++) {
        const int i = RowStep(mP, row, j);
        const Step& s = tr.steps[i];
        const IRECT c(CellX(j), y + 1, CellX(j) + kCellW, y + kRowH - 1);
        const bool in = i < len;
        IColor fill = kWhite;
        if (!in) fill = kOut;
        else if (s.on) { fill = kRed; fill.A = (int)(255 * (0.2 + 0.8 * s.chance / 100.0)); }
        if (in && s.on) g.FillRoundRect(kWhite, c, 6.f);
        g.FillRoundRect(fill, c, 6.f);
        const bool selected = !mP.mTrackView && t == mP.mTrack && i == mP.mStep;
        if (selected) g.DrawRoundRect(kInk, c.GetPadded(-1.25f), 6.f, nullptr, 2.5f);
        else g.DrawRoundRect(in ? kCardLine : kLine, c.GetPadded(-0.5f), 6.f, nullptr, 1.f);
        if (in && s.on && s.ratchet > 1) {   // small ticks: ratchet repeats
          for (int k = 0; k < s.ratchet; k++) g.FillRect(kWhite, IRECT(c.L + 8 + k * 8, c.B - 9, c.L + 13 + k * 8, c.B - 6));
        }
        if (i == ph) g.FillRoundRect(kInk, IRECT(c.L + 6, c.T + 4, c.R - 6, c.T + 8), 2.f);
      }
    }
  }

  bool IsDirty() override {
    std::string k = std::to_string(mP.mRev) + "/" + std::to_string(mP.mTrack) + "/" + std::to_string(mP.mStep) + "/" +
                    std::to_string(mP.mPage) + (mP.mTrackView ? "t" : "s") + (mP.Playing() ? "p" : "-");
    if (mP.Playing()) for (int t = 0; t < odd::kTracks; t++) k += "," + std::to_string(mP.PlayingStep(t));
    if (k != mKey) { mKey = k; return true; }
    return IControl::IsDirty();
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    mDragTrack = -1; mPaint = -1;
    const int row = RowAt(y);
    if (row < 0) return;
    const int t = RowTrack(mP, row);
#if ODD_SINGLE
    if (x <= kHeadR) { mP.mPage = row; mP.Touch(); return; }
#endif
    if (x <= kHeadR) {
      if (MuteRect(t).Contains(x, y)) { mP.Edit([t](Pattern& pat) { pat.tracks[t].mute = !pat.tracks[t].mute; }); return; }
      mP.mTrack = t; mP.mTrackView = true; mP.Touch();
      mDragTrack = t; mDownX = x; mDownY = y;   // dragging a header exports that track
      return;
    }
    const int j = ColAt(x);
    if (j < 0) return;
    const int i = RowStep(mP, row, j);
    if (i >= TrackLen(mP.Pat(), t)) return;
    if (ODD_SINGLE && mP.mPage != row) { mP.mPage = row; }
    const bool on = mP.Pat().tracks[t].steps[i].on;
    const bool selected = !mP.mTrackView && t == mP.mTrack && i == mP.mStep;
    mP.mTrack = t; mP.mStep = i; mP.mTrackView = false; mP.Touch();
    if (mod.R || mod.A) return;                          // select only
    if (!on) { mPaint = 1; mP.Edit([t, i](Pattern& pat) { pat.tracks[t].steps[i].on = 1; }); }
    else if (selected) { mPaint = 0; mP.Edit([t, i](Pattern& pat) { pat.tracks[t].steps[i].on = 0; }); }
    mPaintTrack = t; mPaintRow = row;
  }

  void OnMouseDrag(float x, float y, float, float, const IMouseMod&) override {
    if (mDragTrack >= 0) {
      if (std::fabs(x - mDownX) + std::fabs(y - mDownY) > 6) {
        const int t = mDragTrack; mDragTrack = -1;
        const std::string path = mP.TempMidiPath(t);
        if (mP.WriteMidiFile(path.c_str(), t)) GetUI()->InitiateExternalFileDragDrop(path.c_str(), IRECT(kHeadL, RowY(t), kHeadR, RowY(t) + kRowH));
      }
      return;
    }
    if (mPaint < 0) return;                              // drag across a row: add or remove steps
    const int j = ColAt(x);
    if (j < 0) return;
    const int t = mPaintTrack, i = RowStep(mP, mPaintRow, j), v = mPaint;
    if (i >= TrackLen(mP.Pat(), t) || mP.Pat().tracks[t].steps[i].on == v) return;
    mP.Edit([t, i, v](Pattern& pat) { pat.tracks[t].steps[i].on = (uint8_t)v; }, false);
  }

private:
  static int RowAt(float y) { for (int r = 0; r < kRows; r++) if (y >= RowY(r) && y < RowY(r) + kRowH) return r; return -1; }
  static IRECT MuteRect(int t) { const float y = RowY(t); return IRECT(kHeadR - 40, y + 10, kHeadR - 10, y + 38); }
  Oddstep& mP;
  std::string mKey;
  int mDragTrack = -1, mPaint = -1, mPaintTrack = 0, mPaintRow = 0;
  float mDownX = 0, mDownY = 0;
};

// ---------------------------------------------------------------- lanes under the tabs

class Lanes : public IControl {
public:
  Lanes(Oddstep& p) : IControl(IRECT(kHeadL, kLanesT, kGridR, kLanesT + 3 * kLaneH)), mP(p) {}

  void Draw(IGraphics& g) override {
    const Pattern& pat = mP.Pat();
    const int t = mP.mTrack;
    const auto lanes = LanesFor(EffectiveTab(mP));
    const int len = TrackLen(pat, t);
    for (size_t r = 0; r < lanes.size(); r++) {
      const Field* f = lanes[r];
      const float y0 = kLanesT + r * kLaneH;
      const bool lm = f->lane >= 0 && ((pat.tracks[t].laneMute >> f->lane) & 1);
      const IRECT mr = MuteRect((int)r);
      g.FillRoundRect(lm ? kInk : kWhite, mr, 8.f);
      g.DrawRoundRect(lm ? kInk : kLine, mr.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
      g.DrawText(Txt(g, 16.f, lm ? kWhite : kInkSoft, kBold), "M", mr);
      const IRECT dice = DiceRect((int)r);
      g.FillRoundRect(kWhite, dice, 8.f);
      g.DrawRoundRect(kLine, dice.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
      DrawDice(g, dice.GetPadded(-11.f), kRed);
      Label(g, LaneTitle(f), IRECT(dice.R + 12, y0 + 26, kHeadR, y0 + 48), 17.f, kInk, kBold);
      Label(g, f->sub, IRECT(dice.R + 12, y0 + 48, kHeadR, y0 + 68), 15.f, kInkDim, kRegular);
      for (int j = 0; j < 16; j++) {
        const int i = mP.mPage * 16 + j;
        const Step& s = pat.tracks[t].steps[i];
        const bool live = s.on && i < len;
        const float frac = (float)(f->get(s) - f->lo) / (float)(f->hi - f->lo);
        const float hgt = std::max(4.f, frac * kBarMax);
        const float x = CellX(j) + 5, bottom = y0 + kBarBottom;
        IColor c = FieldColor(f);
        if (!live) c.A = 80;
        if (lm) c.A = (int)(c.A * 0.35f);
        const IRECT bar(x, bottom - hgt, x + kCellW - 10, bottom);
        g.FillRoundRect(c, bar, 4.f, 4.f, 1.f, 1.f);
        if (!mP.mTrackView && i == mP.mStep) g.DrawRoundRect(kInk, bar.GetPadded(2.f), 5.f, nullptr, 2.f);
        if (live) {
          std::string txt = f->text(pat, t, s);
          const size_t sp = txt.find(' '); if (sp != std::string::npos) txt = txt.substr(0, sp);
          if (f == &kChance || f == &kPitchVar || f == &kGateVar || f == &kRatchetChance || f == &kRatchetVar || f == &kGate)
            if (!txt.empty() && txt.back() == '%') txt.pop_back();
          g.DrawText(Fit(g, Txt(g, 14.f, kInkSoft, kSemi), txt.c_str(), kCellW), txt.c_str(), IRECT(CellX(j), bottom + 2, CellX(j) + kCellW, bottom + 22));
        }
      }
    }
  }

  bool IsDirty() override {
    const std::string k = std::to_string(mP.mRev) + "/" + std::to_string(mP.mTrack) + "/" + std::to_string(mP.mStep) + "/" +
                          std::to_string(mP.mPage) + "/" + std::to_string(EffectiveTab(mP)) + (mP.mTrackView ? "t" : "s");
    if (k != mKey) { mKey = k; return true; }
    return IControl::IsDirty();
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    const auto lanes = LanesFor(EffectiveTab(mP));
    mRow = -1;
    for (size_t r = 0; r < lanes.size(); r++) {
      if (MuteRect((int)r).Contains(x, y) && lanes[r]->lane >= 0) {   // Alt: this lane on every track
        const int lane = lanes[r]->lane, t = mP.mTrack;
        const bool all = mod.A || mod.S;
        const bool to = !((mP.Pat().tracks[t].laneMute >> lane) & 1);
        mP.Edit([=](Pattern& pat) {
          for (int k = all ? 0 : t; k < (all ? kUiTracks : t + 1); k++)
            pat.tracks[k].laneMute = (uint16_t)(to ? (pat.tracks[k].laneMute | (1u << lane)) : (pat.tracks[k].laneMute & ~(1u << lane)));
        });
        return;
      }
      if (DiceRect((int)r).Contains(x, y)) {
        if (lanes[r]->lane >= 0) mP.RandomizeLane(mod.A || mod.S ? -1 : mP.mTrack, lanes[r]->lane);
        return;
      }
      const float y0 = kLanesT + r * kLaneH;
      if (y >= y0 && y < y0 + kLaneH && x >= kGridL - 4) { mRow = (int)r; break; }
    }
    if (mRow < 0) return;
    mFirst = true;
    Paint(x, y, mod);
  }
  void OnMouseDrag(float x, float y, float, float, const IMouseMod& mod) override { if (mRow >= 0) Paint(x, y, mod); }
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override { OnMouseDown(x, y, mod); }

private:
  static constexpr float kBarMax = 64.f, kBarBottom = 82.f;
  static IRECT MuteRect(int r) { const float y0 = kLanesT + r * kLaneH; return IRECT(kHeadL, y0 + 26, kHeadL + 40, y0 + 70); }
  static IRECT DiceRect(int r) { const float y0 = kLanesT + r * kLaneH; return IRECT(kHeadL + 46, y0 + 26, kHeadL + 90, y0 + 70); }

  void Paint(float x, float y, const IMouseMod& mod) {
    const auto lanes = LanesFor(EffectiveTab(mP));
    if (mRow >= (int)lanes.size()) return;
    const Field* f = lanes[mRow];
    const int j = ColAt(x);
    if (j < 0) return;
    const float bottom = kLanesT + mRow * kLaneH + kBarBottom;
    const float frac = std::clamp((bottom - y) / kBarMax, 0.f, 1.f);
    const int v = f->lo + (int)std::lround(frac * (f->hi - f->lo));
    const int t = mP.mTrack, i = mP.mPage * 16 + j;
    const bool all = mod.A;   // alt: the whole track
    const int len = TrackLen(mP.Pat(), t);
    mP.Edit([f, t, i, v, all, len](Pattern& pat) {
      if (all) { for (int k = 0; k < len; k++) f->set(pat.tracks[t].steps[k], v); }
      else f->set(pat.tracks[t].steps[i], v);
    }, mFirst);
    mFirst = false;
    if (!all) { mP.mStep = i; mP.mTrackView = false; mP.Touch(); }
  }

  Oddstep& mP;
  std::string mKey;
  int mRow = -1;
  bool mFirst = true;
};

// ---------------------------------------------------------------- inspector (one step, or one track)

class Inspector : public IControl {
public:
  Inspector(Oddstep& p) : IControl(IRECT(kInspL, kInspT, kInspR, kInspB)), mP(p) {}

  void Draw(IGraphics& g) override {
    g.FillRoundRect(kCard, mRECT, 12.f);
    g.DrawRoundRect(kCardLine, mRECT.GetPadded(-0.75f), 12.f, nullptr, 1.5f);
    const Pattern& pat = mP.Pat();
    const int t = mP.mTrack;
    const float L = mRECT.L + 20, R = mRECT.R - 20;
    char title[48];
    if (ODD_SINGLE) std::snprintf(title, sizeof title, mP.mTrackView ? "Track" : "Step %d", mP.mStep + 1);
    else if (mP.mTrackView) std::snprintf(title, sizeof title, "Track %c", 'A' + t);
    else std::snprintf(title, sizeof title, "Track %c \xC2\xB7 Step %d", 'A' + t, mP.mStep + 1);
    Label(g, mP.mTrackView ? "TRACK SETTINGS" : "STEP INSPECTOR", IRECT(L, mRECT.T + 14, R, mRECT.T + 34), 14.f, kInkDim, kBold);
    Label(g, title, IRECT(L, mRECT.T + 34, R, mRECT.T + 66), 24.f, kInk, kBold);
    mRows.clear();
    if (mP.mTrackView) DrawTrack(g, pat, t, L, R);
    else DrawStep(g, pat, t, L, R);
    // footer buttons
    mButtons.clear();
    const float bt = mRECT.B - 64, bb = mRECT.B - 20;
    std::vector<std::string> names = mP.mTrackView ? std::vector<std::string>{ "Clear track", "Randomize track" }
                                                   : std::vector<std::string>{ "Copy step", mHaveStepClip ? "Paste step" : "", "Randomize step" };
    names.erase(std::remove(names.begin(), names.end(), std::string()), names.end());
    if (!ODD_SINGLE && mP.mTrackView) {
      const IRECT b(L, bt - 52, R, bb - 52);
      g.FillRoundRect(kWhite, b, 8.f);
      g.DrawRoundRect(kRed, b.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
      DrawDice(g, IRECT(b.L + 14, b.MH() - 11, b.L + 36, b.MH() + 11), kRed);
      g.DrawText(Txt(g, 16.f, kRedDeep, kBold), "Randomize all tracks", b);
      mButtons.push_back({ b, "Randomize all tracks" });
    }
    const float w = (R - L - 8.f * (names.size() - 1)) / names.size();
    for (size_t k = 0; k < names.size(); k++) {
      const IRECT b(L + k * (w + 8), bt, L + k * (w + 8) + w, bb);
      const bool red = k == names.size() - 1;
      g.FillRoundRect(red ? kRed : kWhite, b, 8.f);
      g.DrawRoundRect(red ? kRedDark : kLine, b.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
      g.DrawText(Fit(g, Txt(g, 16.f, red ? kWhite : kInk, kSemi), names[k].c_str(), b.W() - 10), names[k].c_str(), b);
      mButtons.push_back({ b, names[k] });
    }
  }

  bool IsDirty() override {
    const std::string k = std::to_string(mP.mRev) + "/" + std::to_string(mP.mTrack) + "/" + std::to_string(mP.mStep) +
                          (mP.mTrackView ? "t" : "s") + std::to_string(mP.Learning()) + (mHaveStepClip ? "c" : "");
    if (k != mKey) { mKey = k; return true; }
    return IControl::IsDirty();
  }

  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    mActive = -1;
    for (auto& b : mButtons) if (b.r.Contains(x, y)) { Press(b.name); return; }
    for (size_t k = 0; k < mRows.size(); k++) {
      const Row& row = mRows[k];
      if (!row.r.Contains(x, y)) continue;
      if (row.kind == Row::kMenu) { OpenMenu(row); return; }
      if (row.kind == Row::kToggle) { SetRow(row, row.cur ? 0 : 1, true); return; }
      if (row.kind == Row::kCycle) { SetRow(row, row.cur >= row.f->hi ? row.f->lo : row.cur + 1, true); return; }
      if (row.kind == Row::kSeg) { SetRow(row, x < row.r.MW() ? 1 : 0, true); return; }
      if (row.kind == Row::kLearn) { mP.LearnNote(mP.Learning() == mP.mTrack ? -1 : mP.mTrack); SetDirty(false); return; }
      mActive = (int)k;
      mFirst = true;
      mStartY = y; mStartV = row.cur;
      if (row.kind == Row::kSlider) Drag(x, y, mod);
      return;
    }
  }
  void OnMouseDrag(float x, float y, float, float, const IMouseMod& mod) override { if (mActive >= 0) Drag(x, y, mod); }
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override {
    for (const Row& row : mRows) if (row.r.Contains(x, y) && row.kind == Row::kSlider && row.f && row.f->bipolar) { SetRow(row, 0, true); return; }
    OnMouseDown(x, y, mod);
  }
  void OnPopupMenuSelection(IPopupMenu* menu, int) override {
    if (!menu || menu->GetChosenItemIdx() < 0 || mMenuRow < 0) return;
    const int idx = menu->GetChosenItemIdx(), t = mP.mTrack;
    switch (mMenuRow) {
    case kSetChannel: mP.Edit([=](Pattern& p) { p.tracks[t].channel = (uint8_t)(idx + 1); }); break;
    case kSetLength: mP.Edit([=](Pattern& p) { p.tracks[t].length = (uint8_t)idx; }); break;
    case kSetDivision: mP.Edit([=](Pattern& p) { p.tracks[t].division = (uint8_t)idx; }); break;
    case kSetDirection: mP.Edit([=](Pattern& p) { p.tracks[t].direction = (uint8_t)idx; }); break;
    case kSetSwing: mP.Edit([=](Pattern& p) { p.tracks[t].swing = (int8_t)(idx == 0 ? -1 : 49 + idx); }); break;
    case kSetScale: mP.Edit([=](Pattern& p) { p.tracks[t].scale = (int8_t)(idx - 1); }); break;
    }
    mMenuRow = -1;
  }

private:
  enum { kSetChannel = 100, kSetNote, kSetLength, kSetDivision, kSetDirection, kSetSwing, kSetScale, kSetDrum };
  struct Row {
    enum Kind { kSlider, kToggle, kCycle, kMenu, kDragValue, kSeg, kLearn } kind;
    IRECT r;
    const Field* f;   // step field (nullptr for track settings)
    int id;           // track setting id
    int cur;
    bool allSteps;
  };
  struct Button { IRECT r; std::string name; };

  void DrawSliderRow(IGraphics& g, float L, float R, float y, const std::string& name, const std::string& value, float frac, bool bipolar, bool dim) {
    Label(g, name, IRECT(L, y, R - 120, y + 24), 16.f, dim ? kInkOff : kInkSoft, kSemi);
    g.DrawText(Txt(g, 16.f, dim ? kInkOff : kInk, kBold, EAlign::Far), value.c_str(), IRECT(R - 150, y, R, y + 24));
    const IRECT tr(L, y + 30, R, y + 36);
    g.FillRoundRect(kTrackBar, tr, 3.f);
    if (dim) return;
    if (bipolar) {
      const float mid = tr.MW(), x = tr.L + frac * tr.W();
      g.FillRect(kInkDim, IRECT(mid - 1, tr.T - 3, mid + 1, tr.B + 3));
      g.FillRoundRect(kRed, IRECT(std::min(mid, x), tr.T, std::max(mid, x) + 2, tr.B), 3.f);
    } else g.FillRoundRect(kRed, IRECT(tr.L, tr.T, tr.L + std::max(3.f, frac * tr.W()), tr.B), 3.f);
  }

  void DrawStep(IGraphics& g, const Pattern& pat, int t, float L, float R) {
    const Step& s = pat.tracks[t].steps[mP.mStep];
    const bool drum = pat.tracks[t].drum;
    const Field* fields[] = { &kOn, &kChance, &kVelocity, &kPitch, &kPitchVar, &kPitchRange, &kGate, &kGateVar, &kGateRange,
                              &kRatchet, &kRatchetType, &kRatchetChance, &kRatchetVar, &kTie, &kNudge };
    float y = mRECT.T + 84;
    for (const Field* f : fields) {
      const bool dim = drum && (f == &kPitchVar || f == &kPitchRange);
      const int v = f->get(s);
      const float frac = (float)(v - f->lo) / (float)(f->hi - f->lo);
      std::string val = f->text(pat, t, s);
      if (dim) val = "\xE2\x80\x94";
      DrawSliderRow(g, L, R, y, f->name, val, frac, f->bipolar, dim);
      Row::Kind kind = Row::kSlider;
      if (f == &kOn || f == &kTie) kind = Row::kToggle;
      else if (f == &kRatchetType) kind = Row::kCycle;
      if (!dim && !(drum && f == &kPitch)) mRows.push_back({ kind, IRECT(L, y - 4, R, y + 42), f, 0, v, false });
      y += 51;
    }
  }

  void DrawTrack(IGraphics& g, const Pattern& pat, int t, float L, float R) {
    const Track& tr = pat.tracks[t];
    // Drum / Melodic
    const IRECT seg(L, mRECT.T + 82, R, mRECT.T + 124);
    for (int k = 0; k < 2; k++) {
      const IRECT h = k == 0 ? seg.GetFromLeft(seg.W() / 2) : seg.GetFromRight(seg.W() / 2);
      const bool on = (k == 0) == (tr.drum != 0);
      g.FillRoundRect(on ? kRed : kWhite, h, k == 0 ? 8.f : 0.f, k == 0 ? 0.f : 8.f, k == 0 ? 0.f : 8.f, k == 0 ? 8.f : 0.f);
      g.DrawText(Txt(g, 16.f, on ? kWhite : kInk, kBold), k == 0 ? "Drum" : "Melodic", h);
    }
    g.DrawRoundRect(kLine, seg.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
    mRows.push_back({ Row::kSeg, seg, nullptr, kSetDrum, tr.drum, false });

    // settings, two columns
    char b[32];
    std::vector<std::pair<std::string, std::string>> cells;
    std::vector<int> ids;
    auto add = [&](const char* k, const std::string& v, int id) { cells.push_back({ k, v }); ids.push_back(id); };
    add("MIDI channel", std::to_string(tr.channel), kSetChannel);
    add(tr.drum ? "Note (fixed)" : "Base note", NoteName(tr.baseNote), kSetNote);
    std::snprintf(b, sizeof b, tr.length ? "%d steps" : "Pattern (%d)", TrackLen(pat, t)); add("Length", b, kSetLength);
    add("Clock division", kDivNames[std::min<int>(tr.division, odd::kNumDivisions - 1)], kSetDivision);
    add("Direction", kDirNames[std::min<int>(tr.direction, odd::kNumDirections - 1)], kSetDirection);
    std::snprintf(b, sizeof b, tr.swing < 0 ? "Pattern (%d%%)" : "%d%% (own)", tr.swing < 0 ? pat.swing : tr.swing); add("Swing", b, kSetSwing);
    add("Scale", tr.drum ? "\xE2\x80\x94 (drum)" : (tr.scale < 0 ? std::string("Pattern (") + odd::ScaleName(pat.scale) + ")" : std::string(odd::ScaleName(tr.scale))), kSetScale);
    const float cw = (R - L - 8) / 2, ch = 54;
    float y = seg.B + 12;
    for (size_t k = 0; k <= cells.size(); k++) {
      const IRECT c(L + (k % 2) * (cw + 8), y + (k / 2) * (ch + 8), L + (k % 2) * (cw + 8) + cw, y + (k / 2) * (ch + 8) + ch);
      if (k == cells.size()) {   // Learn
        const bool learning = mP.Learning() == t;
        g.FillRoundRect(learning ? kRed : kWhite, c, 6.f);
        g.DrawRoundRect(kRed, c.GetPadded(-0.75f), 6.f, nullptr, 1.5f);
        g.DrawText(Txt(g, 16.f, learning ? kWhite : kRedDeep, kBold), learning ? "Play a note\xE2\x80\xA6" : "Learn note", c);
        mRows.push_back({ Row::kLearn, c, nullptr, 0, 0, false });
        break;
      }
      const bool off = tr.drum && ids[k] == kSetScale;
      g.FillRoundRect(kWhite, c, 6.f);
      g.DrawRoundRect(kCardLine, c.GetPadded(-0.75f), 6.f, nullptr, 1.f);
      Label(g, cells[k].first, IRECT(c.L + 10, c.T + 5, c.R - 8, c.T + 24), 13.f, kInkDim, kSemi);
      Label(g, cells[k].second, IRECT(c.L + 10, c.T + 24, c.R - 8, c.B - 5), 17.f, off ? kInkOff : kInk, kBold);
      if (!off) mRows.push_back({ ids[k] == kSetNote ? Row::kDragValue : Row::kMenu, c, nullptr, ids[k], tr.baseNote, false });
    }
    y += 4 * (ch + 8) + 10;

    // the same settings for every step
    Label(g, "SET ALL STEPS", IRECT(L, y, R, y + 20), 14.f, kInkDim, kBold);
    y += 30;
    const int len = TrackLen(pat, t);
    std::vector<const Field*> all = { &kChance, &kVelocity };
    if (!tr.drum) all.push_back(&kPitchVar);
    for (const Field* f : { &kGate, &kGateVar, &kRatchetChance, &kNudge }) all.push_back(f);
    for (const Field* f : all) {
      const int v0 = f->get(tr.steps[0]);
      bool mixed = false;
      for (int i = 1; i < len; i++) if (f->get(tr.steps[i]) != v0) { mixed = true; break; }
      const float frac = (float)(v0 - f->lo) / (float)(f->hi - f->lo);
      DrawSliderRow(g, L, R, y, f->name, mixed ? "mixed" : f->text(pat, t, tr.steps[0]), mixed ? (f->bipolar ? 0.5f : 0.f) : frac, f->bipolar, false);
      mRows.push_back({ Row::kSlider, IRECT(L, y - 4, R, y + 42), f, 0, v0, true });
      y += 51;
    }
  }

  void SetRow(const Row& row, int v, bool undoable) {
    const int t = mP.mTrack, i = mP.mStep;
    if (row.f) {
      const Field* f = row.f;
      const bool all = row.allSteps;
      mP.Edit([=](Pattern& p) {
        if (all) { const int len = TrackLen(p, t); for (int k = 0; k < len; k++) f->set(p.tracks[t].steps[k], v); }
        else f->set(p.tracks[t].steps[i], v);
      }, undoable);
    } else if (row.id == kSetDrum) mP.Edit([=](Pattern& p) { p.tracks[t].drum = (uint8_t)v; });
    else if (row.id == kSetNote) mP.Edit([=](Pattern& p) { p.tracks[t].baseNote = (uint8_t)std::clamp(v, 0, 127); }, undoable);
  }

  void Drag(float x, float y, const IMouseMod& mod) {
    const Row& row = mRows[mActive];
    if (row.kind == Row::kDragValue) {   // base note: drag up/down, a semitone per 8 px (shift: finer)
      const int v = mStartV + (int)std::lround((mStartY - y) / (mod.S ? 24.f : 8.f));
      SetRow(row, v, mFirst);
    } else {
      const float frac = std::clamp((x - row.r.L) / row.r.W(), 0.f, 1.f);
      SetRow(row, row.f->lo + (int)std::lround(frac * (row.f->hi - row.f->lo)), mFirst);
    }
    mFirst = false;
  }

  void OpenMenu(const Row& row) {
    const Pattern& pat = mP.Pat();
    const Track& tr = pat.tracks[mP.mTrack];
    mMenu.Clear();
    auto item = [&](const std::string& s, bool checked) { auto* it = mMenu.AddItem(s.c_str()); if (checked) it->SetChecked(true); };
    switch (row.id) {
    case kSetChannel: for (int c = 1; c <= 16; c++) item("Channel " + std::to_string(c), tr.channel == c); break;
    case kSetLength: item("Pattern length (" + std::to_string(pat.length) + ")", tr.length == 0); for (int l = 1; l <= odd::kSteps; l++) item(std::to_string(l) + " steps", tr.length == l); break;
    case kSetDivision: for (int d = 0; d < odd::kNumDivisions; d++) item(kDivNames[d], tr.division == d); break;
    case kSetDirection: for (int d = 0; d < odd::kNumDirections; d++) item(kDirNames[d], tr.direction == d); break;
    case kSetSwing: item("Pattern swing (" + std::to_string(pat.swing) + "%)", tr.swing < 0); for (int s = 50; s <= 75; s++) item(std::to_string(s) + "%", tr.swing == s); break;
    case kSetScale: item(std::string("Pattern scale (") + odd::ScaleName(pat.scale) + ")", tr.scale < 0); for (int s = 0; s < odd::kNumScales; s++) item(odd::ScaleName(s), tr.scale == s); break;
    }
    mMenuRow = row.id;
    GetUI()->CreatePopupMenu(*this, mMenu, row.r);
  }

  void Press(const std::string& name) {
    const int t = mP.mTrack, i = mP.mStep;
    if (name == "Clear track") mP.ClearTrack(t);
    else if (name == "Randomize track") mP.RandomizeTrack(t);
    else if (name == "Randomize all tracks") mP.RandomizeAllTracks();
    else if (name == "Randomize step") mP.RandomizeStep(t, i);
    else if (name == "Copy step") { mStepClip = mP.Pat().tracks[t].steps[i]; mHaveStepClip = true; SetDirty(false); }
    else if (name == "Paste step" && mHaveStepClip) { const Step s = mStepClip; mP.Edit([=](Pattern& p) { p.tracks[t].steps[i] = s; }); }
  }

  Oddstep& mP;
  std::string mKey;
  std::vector<Row> mRows;
  std::vector<Button> mButtons;
  int mActive = -1, mMenuRow = -1, mStartV = 0;
  float mStartY = 0;
  bool mFirst = true;
  IPopupMenu mMenu;
  Step mStepClip;
  bool mHaveStepClip = false;
};

// ---------------------------------------------------------------- scale picker (drawn over the window)

class ScalePicker : public IControl {
public:
  ScalePicker(Oddstep& p) : IControl(IRECT(0, 0, PLUG_WIDTH, PLUG_HEIGHT)), mP(p) {}

  void Draw(IGraphics& g) override {
    g.FillRect(IColor(110, 23, 25, 28), mRECT);
    const IRECT b = Box();
    g.FillRoundRect(kCard, b, 14.f);
    g.DrawRoundRect(kLine, b.GetPadded(-0.75f), 14.f, nullptr, 1.5f);
    const Pattern& pat = mP.Pat();
    const float L = b.L + 28, R = b.R - 28;
    Label(g, "SCALE", IRECT(L, b.T + 22, R, b.T + 42), 14.f, kInkDim, kBold);
    const std::string title = std::string(kRootNames[pat.root]) + " " + odd::ScaleName(pat.scale);
    Label(g, title, IRECT(L, b.T + 42, R - 140, b.T + 76), 26.f, kInk, kBold);
    Chip(g, DoneRect(), "Done", true);
    Label(g, "Root", IRECT(L, RootRect(0).T - 28, R, RootRect(0).T - 6), 16.f, kInk, kBold);
    for (int i = 0; i < 12; i++) Chip(g, RootRect(i), kRootNames[i], pat.root == i);
    Label(g, "Scale", IRECT(L, ScaleRect(0).T - 28, R, ScaleRect(0).T - 6), 16.f, kInk, kBold);
    for (int s = 0; s < odd::kNumScales; s++) Chip(g, ScaleRect(s), odd::ScaleName(s), pat.scale == s, EAlign::Near);
    Label(g, "Notes in scale \xC2\xB7 click to change (makes it Custom)", IRECT(L, NoteRect(0).T - 28, R, NoteRect(0).T - 6), 16.f, kInk, kBold);
    const uint16_t mask = odd::ScaleMask(pat.scale, pat.customMask);
    for (int k = 0; k < 12; k++) Chip(g, NoteRect(k), kRootNames[(pat.root + k) % 12], (mask >> k) & 1);
    Label(g, "Apply a change", IRECT(L, ApplyRect(0).T, R, ApplyRect(0).B), 16.f, kInk, kBold);
    Chip(g, ApplyRect(0), "Next bar", pat.scaleAtNextBar);
    Chip(g, ApplyRect(1), "Instantly", !pat.scaleAtNextBar);
    Label(g, "Melodic tracks can use their own scale (Track settings). Drum tracks ignore the scale.",
          IRECT(L, b.B - 50, R, b.B - 24), 15.f, kInkDim, kRegular);
  }

  bool IsDirty() override {
    const std::string k = std::to_string(mP.mRev);
    if (k != mKey) { mKey = k; return true; }
    return IControl::IsDirty();
  }

  void OnMouseDown(float x, float y, const IMouseMod&) override {
    if (!Box().Contains(x, y) || DoneRect().Contains(x, y)) { Close(); return; }
    for (int i = 0; i < 12; i++) if (RootRect(i).Contains(x, y)) { mP.Edit([i](Pattern& p) { p.root = (uint8_t)i; }); return; }
    for (int s = 0; s < odd::kNumScales; s++)
      if (ScaleRect(s).Contains(x, y)) {
        mP.Edit([s](Pattern& p) { if (s == odd::kNumScales - 1 && p.scale != s) p.customMask = odd::ScaleMask(p.scale, p.customMask); p.scale = (uint8_t)s; });
        return;
      }
    for (int k = 1; k < 12; k++)   // the root stays in
      if (NoteRect(k).Contains(x, y)) {
        mP.Edit([k](Pattern& p) { p.customMask = (uint16_t)(odd::ScaleMask(p.scale, p.customMask) ^ (1 << k)); p.scale = odd::kNumScales - 1; });
        return;
      }
    for (int a = 0; a < 2; a++) if (ApplyRect(a).Contains(x, y)) { mP.Edit([a](Pattern& p) { p.scaleAtNextBar = a == 0; }); return; }
  }

  void Close() { mP.mScalePicker = false; Hide(true); GetUI()->SetAllControlsDirty(); }

private:
  static IRECT Box() { return IRECT(800 - 400, 536 - 330, 800 + 400, 536 + 330); }
  static IRECT DoneRect() { const IRECT b = Box(); return IRECT(b.R - 128, b.T + 30, b.R - 28, b.T + 72); }
  static IRECT RootRect(int i) { const IRECT b = Box(); const float w = (b.W() - 56 - 11 * 6) / 12; return IRECT(b.L + 28 + i * (w + 6), b.T + 122, b.L + 28 + i * (w + 6) + w, b.T + 166); }
  static IRECT ScaleRect(int s) { const IRECT b = Box(); const float w = (b.W() - 56 - 2 * 8) / 3; const int c = s % 3, r = s / 3;
    return IRECT(b.L + 28 + c * (w + 8), b.T + 216 + r * 50, b.L + 28 + c * (w + 8) + w, b.T + 216 + r * 50 + 42); }
  static IRECT NoteRect(int k) { const IRECT b = Box(); const float w = (b.W() - 56 - 11 * 6) / 12; return IRECT(b.L + 28 + k * (w + 6), b.T + 506, b.L + 28 + k * (w + 6) + w, b.T + 556); }
  static IRECT ApplyRect(int a) { const IRECT b = Box(); return IRECT(b.R - 28 - (2 - a) * 128, b.T + 576, b.R - 28 - (2 - a) * 128 + 122, b.T + 614); }
  void Chip(IGraphics& g, const IRECT& r, const char* s, bool on, EAlign a = EAlign::Center) {
    g.FillRoundRect(on ? kRed : kWhite, r, 7.f);
    g.DrawRoundRect(on ? kRedDark : kCardLine, r.GetPadded(-0.75f), 7.f, nullptr, 1.5f);
    const IRECT tr = a == EAlign::Near ? r.GetPadded(-12.f, 0, -6.f, 0) : r;
    g.DrawText(Fit(g, Txt(g, 16.f, on ? kWhite : kInk, on ? kBold : kSemi, a), s, tr.W() - 4), s, tr);
  }
  Oddstep& mP;
  std::string mKey;
};

} // namespace

// ---------------------------------------------------------------- build

void BuildUI(IGraphics* g, Oddstep& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);

  // background and header
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, PLUG_HEIGHT), [](IGraphics& gr, const IRECT& r) {
    gr.FillRect(kBg, r);
    const IRECT h = r.GetFromTop(kHeaderH);
    gr.PathRect(h);
    gr.PathFill(IPattern::CreateLinearGradient(h, EDirection::Vertical, { { kHeadTop, 0.f }, { kHeadBot, 1.f } }));
    gr.DrawLine(kLine, 0, kHeaderH, r.R, kHeaderH, nullptr, 1.5f);
    // the name: "Odd" black, "step" red
    gr.FillCircle(kRed, kPad + 10, kHeaderH / 2, 9);
    IRECT b; const IText odd = Txt(gr, 30.f, kInk, kBold, EAlign::Near);
    const float w = gr.MeasureText(odd, "Odd|", b) - gr.MeasureText(odd, "|", b);
    gr.DrawText(odd, "Odd", IRECT(kPad + 28, 0, kPad + 200, kHeaderH));
    gr.DrawText(Txt(gr, 30.f, kRed, kBold, EAlign::Near), "step", IRECT(kPad + 28 + w, 0, kPad + 260, kHeaderH));
#if ODD_SINGLE
    {   // the "ONE" tag after the name
      const float sw = gr.MeasureText(odd, "Oddstep|", b) - gr.MeasureText(odd, "|", b);
      const IRECT tag(kPad + 36 + sw, kHeaderH / 2 - 13, kPad + 36 + sw + 52, kHeaderH / 2 + 13);
      gr.FillRoundRect(kInk, tag, 5.f);
      gr.DrawText(Txt(gr, 14.f, kWhite, kBold), "ONE", tag);
    }
#endif
    // labels
    if (!ODD_SINGLE) Label(gr, "PAGE (16 STEPS EACH)", IRECT(kHeadL, kPageRowT, kHeadR, kPageRowB), 14.f, kInkDim, kBold);
    gr.DrawLine(kLine, kGridL, kTabsB, kGridR, kTabsB, nullptr, 1.5f);
  }));

  const float hT = 20, hB = 60;
  auto hdr = [&](float x, float w, std::function<std::string()> label, std::function<void(IControl*)> act, std::function<bool()> on = nullptr) {
    auto* b = new Btn(IRECT(x, hT, x + w, hB), std::move(label), std::move(act), std::move(on));
    g->AttachControl(b);
    return b;
  };

  // the header, left to right (a cursor so the buttons pack after the name; Oddstep One's tag is wider)
  float hx = ODD_SINGLE ? 290 : 222;
  auto next = [&](float w, float gap = 6) { const float x = hx; hx += w + gap; return x; };

  // pattern settings
  hdr(next(112), 112, [&p]() { return std::to_string(p.Pat().length) + " steps"; }, nullptr)
    ->Menu([&p](IPopupMenu& m) { for (int l = 1; l <= odd::kSteps; l++) { auto* it = m.AddItem((std::to_string(l) + " steps").c_str()); if (l == p.Pat().length) it->SetChecked(true); } },
           [&p](int i) { p.Edit([i](Pattern& pat) { pat.length = (uint8_t)(i + 1); }); if (p.mPage * 16 >= i + 1) { p.mPage = i / 16; p.Touch(); } })
    ->SetTooltip("Pattern length. A track can have its own length in its settings.");
  auto* scaleBtn = hdr(next(ODD_SINGLE ? 160 : 178), ODD_SINGLE ? 160 : 178, [&p]() { return std::string(kRootNames[p.Pat().root]) + " " + odd::ScaleName(p.Pat().scale); }, nullptr);
  scaleBtn->SetTooltip("Scale");
  hdr(next(108, 14), 108, [&p]() { return "Swing " + std::to_string(p.Pat().swing) + "%"; }, nullptr)
    ->Menu([&p](IPopupMenu& m) { for (int s = 50; s <= 75; s++) { auto* it = m.AddItem((std::to_string(s) + "%").c_str()); if (s == p.Pat().swing) it->SetChecked(true); } },
           [&p](int i) { p.Edit([i](Pattern& pat) { pat.swing = (uint8_t)(50 + i); }); });

  hdr(next(62), 62, L("Undo"), [&p](IControl*) { p.Undo(); })->Enabled([&p]() { return p.CanUndo(); });
  hdr(next(72), 72, L("Freeze"), [&p](IControl*) { p.Freeze(); p.Touch(); })->SetTooltip("Remember the pattern as it is now");
  hdr(next(72, 14), 72, L("Revert"), [&p](IControl*) { p.Revert(); })->Enabled([&p]() { return p.HasFrozen(); });

  // Capture (+ its length) and Slip
  hdr(next(88, 2), 88, L("Capture"), [&p](IControl*) { p.ToggleCapture(); }, [&p]() { return p.Pat().capture != 0; })
    ->SetTooltip("Capture: keep looping the last steps you heard (how many: the menu next to it). Click again to let go.");
  hdr(next(50), 50, [&p]() { return std::to_string(p.Pat().captureLen); }, nullptr)
    ->Menu([&p](IPopupMenu& m) { for (int n : { 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64 }) { auto* it = m.AddItem((std::to_string(n) + " steps").c_str()); if (n == p.Pat().captureLen) it->SetChecked(true); } },
           [&p](int i) { static const int k[13] = { 2, 3, 4, 5, 6, 7, 8, 12, 16, 24, 32, 48, 64 }; const int n = k[std::clamp(i, 0, 12)]; p.Edit([n](Pattern& pat) { pat.captureLen = (uint8_t)n; }, false); })
    ->SetTooltip("How many steps Capture keeps");
  hdr(next(90, 14), 90, [&p]() { return "Slip " + std::to_string(p.Pat().slip) + "%"; }, nullptr)
    ->Menu([&p](IPopupMenu& m) { for (int v = 0; v <= 50; v += 5) { auto* it = m.AddItem((std::to_string(v) + "%").c_str()); if (v == p.Pat().slip) it->SetChecked(true); } },
           [&p](int i) { const int v = i * 5; p.Edit([v](Pattern& pat) { pat.slip = (uint8_t)v; }, false); })
    ->SetTooltip("Slip: each time round, the chance a captured step plays fresh dice, so the loop drifts");

  hdr(next(66, 4), 66, L("Seed"), [&p](IControl*) { p.Edit([](Pattern& pat) { pat.seedLocked = !pat.seedLocked; }, false); },
      [&p]() { return p.Pat().seedLocked != 0; })
    ->SetTooltip("Seed lock. Off: the dice roll again every time the pattern comes round. On: every pass plays the same rolls, and Drag MIDI exports exactly those.");
  hdr(next(46, 12), 46, L(""), [&p](IControl*) { p.NewRoll(); })->Dice()->SetTooltip("New roll: a new set of dice rolls (a new seed). Your steps don't change.");
  hdr(next(78, 12), 78, [&p]() { for (int i = 0; i < 4; i++) if (std::fabs(p.Scale() - kScales[i]) < 0.01f) return std::string(kScaleNames[i]); return std::string("Size"); }, nullptr)
    ->Menu([&p](IPopupMenu& m) { for (int i = 0; i < 4; i++) { auto* it = m.AddItem(kScaleNames[i]); if (std::fabs(p.Scale() - kScales[i]) < 0.01f) it->SetChecked(true); } },
           [&p](int i) { p.SetScale(kScales[i]); })
    ->SetTooltip("Window size");
  const float dragL = hx, barsL = 1572 - 82;
  auto* drag = new Btn(IRECT(dragL, hT, barsL - 4, hB), L("Drag MIDI"), nullptr, nullptr, Btn::kRedBtn);
  drag->Down([&p](IControl* c, const IMouseMod&) {
    const std::string path = p.TempMidiPath(-1);
    if (p.WriteMidiFile(path.c_str(), -1)) c->GetUI()->InitiateExternalFileDragDrop(path.c_str(), c->GetRECT());
  });
  drag->SetTooltip(ODD_SINGLE ? "Drag the pattern into your DAW as a MIDI clip" : "Drag the pattern into your DAW as a MIDI clip (every track on its own channel). Drag a track's name for just that track.");
  g->AttachControl(drag);
  g->AttachControl((new Btn(IRECT(barsL, hT, 1572, hB), [&p]() { return std::to_string(p.mExportBars) + " bars"; }, nullptr, nullptr, Btn::kRedBtn))
    ->Menu([&p](IPopupMenu& m) { for (int b : { 1, 2, 4, 8, 16, 32 }) { auto* it = m.AddItem((std::to_string(b) + " bars").c_str()); if (b == p.mExportBars) it->SetChecked(true); } },
           [&p](int i) { static const int k[6] = { 1, 2, 4, 8, 16, 32 }; p.mExportBars = k[std::clamp(i, 0, 5)]; p.Touch(); }));

#if ODD_SINGLE
  // track bar: settings summary (click: track settings; drag: the track's MIDI), mute; row copy buttons
  {
    auto* bar = new Btn(IRECT(kHeadL, kPageRowT, 600, kPageRowB), [&p]() {
      const Track& tr = p.Pat().tracks[0];
      char b[96];
      std::snprintf(b, sizeof b, "%s  \xC2\xB7  Ch %d  \xC2\xB7  %s  \xC2\xB7  %s  \xC2\xB7  %s  \xC2\xB7  %d steps", tr.drum ? "Drum" : "Melodic", tr.channel,
                    NoteName(tr.baseNote).c_str(), kDivNames[std::min<int>(tr.division, odd::kNumDivisions - 1)],
                    kDirNames[std::min<int>(tr.direction, odd::kNumDirections - 1)], TrackLen(p.Pat(), 0));
      return std::string(b); }, [&p](IControl*) { p.mTrackView = true; p.Touch(); }, [&p]() { return p.mTrackView; });
    bar->SetTooltip("Track settings");
    g->AttachControl(bar);
    g->AttachControl(new Btn(IRECT(608, kPageRowT, 700, kPageRowB), L("Mute"),
      [&p](IControl*) { p.Edit([](Pattern& pat) { pat.tracks[0].mute = !pat.tracks[0].mute; }); }, [&p]() { return p.Pat().tracks[0].mute != 0; }));
    const float rx = kGridR - 420;
    g->AttachControl(new Btn(IRECT(rx, kPageRowT, rx + 120, kPageRowB), L("Copy row"), [&p](IControl*) { p.CopyPage(p.mPage); p.Touch(); }));
    g->AttachControl((new Btn(IRECT(rx + 126, kPageRowT, rx + 266, kPageRowB), L("Paste to\xE2\x80\xA6"), nullptr))
      ->Menu([&p](IPopupMenu& m) { for (int r = 0; r < 4; r++) { char b[32]; std::snprintf(b, sizeof b, "Steps %d\xE2\x80\x93%d", r * 16 + 1, r * 16 + 16); m.AddItem(b); } },
             [&p](int r) { p.PastePage(r, 0); })
      ->Enabled([&p]() { return p.HasPageClip(); }));
    g->AttachControl(new Btn(IRECT(rx + 272, kPageRowT, kGridR, kPageRowB), L("Fill all rows"), [&p](IControl*) { p.FillAllPages(p.mPage, 0); }));
  }
#else
  // page row
  for (int pg = 0; pg < 4; pg++) {
    g->AttachControl((new Btn(IRECT(kGridL + pg * 52, kPageRowT, kGridL + pg * 52 + 46, kPageRowB), L(std::to_string(pg + 1).c_str()),
      [&p, pg](IControl*) { p.mPage = pg; p.Touch(); }, [&p, pg]() { return p.mPage == pg; }, Btn::kPlain, 18.f))
      ->Enabled([&p, pg]() { return pg < PagesUsed(p.Pat()); }));
  }
  const float pr = kGridL + 4 * 52 + 14;
  g->AttachControl(new Btn(IRECT(pr, kPageRowT, pr + 110, kPageRowB), L("Copy page"), [&p](IControl*) { p.CopyPage(p.mPage); p.Touch(); }));
  g->AttachControl((new Btn(IRECT(pr + 116, kPageRowT, pr + 240, kPageRowB), L("Paste to\xE2\x80\xA6"), nullptr))
    ->Menu([&p](IPopupMenu& m) { for (int pg = 0; pg < 4; pg++) m.AddItem(("Page " + std::to_string(pg + 1)).c_str()); },
           [&p](int pg) { p.PastePage(pg, p.mAllTracks ? -1 : p.mTrack); })
    ->Enabled([&p]() { return p.HasPageClip(); }));
  g->AttachControl(new Btn(IRECT(pr + 246, kPageRowT, pr + 376, kPageRowB), L("Fill all pages"),
    [&p](IControl*) { p.FillAllPages(p.mPage, p.mAllTracks ? -1 : p.mTrack); }));
  g->AttachControl(new Btn(IRECT(pr + 388, kPageRowT, pr + 496, kPageRowB), L("This track"), [&p](IControl*) { p.mAllTracks = false; p.Touch(); }, [&p]() { return !p.mAllTracks; }));
  g->AttachControl(new Btn(IRECT(pr + 500, kPageRowT, pr + 604, kPageRowB), L("All tracks"), [&p](IControl*) { p.mAllTracks = true; p.Touch(); }, [&p]() { return p.mAllTracks; }));
#endif

  g->AttachControl(new Grid(p));

  // tabs and dice amount
  static const char* const kTabNames[4] = { "Note", "Pitch", "Gate length", "Ratchet" };
  for (int tb = 0; tb < 4; tb++) {
    const float x = kGridL + tb * 150;
    g->AttachControl((new Btn(IRECT(x, kTabsT, x + 144, kTabsB),
      [&p, tb]() { return std::string(tb == 1 && p.Pat().tracks[p.mTrack].drum ? "Pitch (drum: off)" : kTabNames[tb]); },
      [&p, tb](IControl*) { p.mTab = tb; p.Touch(); }, [&p, tb]() { return EffectiveTab(p) == tb; }, Btn::kTab, 18.f))
      ->Enabled([&p, tb]() { return !(tb == 1 && p.Pat().tracks[p.mTrack].drum); }));
  }
  g->AttachControl((new Btn(IRECT(kGridR - 200, kTabsT + 4, kGridR, kTabsB - 6), [&p]() { return "Dice amount: " + std::to_string((int)std::lround(p.mAmount * 100)) + "%"; }, nullptr))
    ->Menu([&p](IPopupMenu& m) { for (int a = 10; a <= 100; a += 10) { auto* it = m.AddItem((std::to_string(a) + "%").c_str()); if (std::lround(p.mAmount * 100) == a) it->SetChecked(true); } },
           [&p](int i) { p.mAmount = (i + 1) / 10.0; p.Touch(); }))
    ->SetTooltip("How far the dice move values: 10% nudges, 100% rerolls. Alt-click a dice to roll that lane on every track.");

  g->AttachControl(new Lanes(p));
  g->AttachControl(new Inspector(p));

  auto* picker = new ScalePicker(p);
  g->AttachControl(picker);
  picker->Hide(!p.mScalePicker);
  scaleBtn->Down([&p, picker](IControl*, const IMouseMod&) { p.mScalePicker = true; picker->Hide(false); picker->SetDirty(false); });

  p.mOnChanged = [g]() { (void)g; };
}

}} // namespace oddplug::ui
