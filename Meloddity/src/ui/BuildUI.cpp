// Meloddity - the editor (layout from the approved mockup "Meloddity – UI mockup", at 4/3 scale)
// SPDX-License-Identifier: MIT
#include "BuildUI.h"
#include "Controls.h"
#include "../Meloddity.h"
#include <cmath>
#include <cstdio>
#include <string>

namespace meloddity { namespace ui {

namespace {

// ---------------------------------------------------------------- layout (1600 x 1296)

constexpr float kPad = 28, kHeaderH = 80, kRight = 1572;
// row 1: melody and key
constexpr float kRow1T = 100, kRow1B = 452, kMelR = 1300, kKeyL = 1320;
constexpr float kFaderL = 48, kFaderColW = 66, kFaderGap = 12, kFaderT = kRow1T + 80, kFaderB = kRow1T + 290;
constexpr float kRangeL = 1016, kRangeColW = 76, kRangeGap = 20;
// row 2: pattern
constexpr float kRow2T = 472, kRow2B = 568;
// row 3: rhythm, velocity and harmony
constexpr float kRow3T = 588, kRow3B = 924, kRhyR = 1052, kVhL = 1072;
constexpr float kCardT = kRow3T + 64, kCardB = kRow3B - 18;
// row 4: LFOs
constexpr float kRow4T = 944, kRow4B = 1280;
constexpr float kLfoCardT = kRow4T + 64, kLfoCardB = kRow4B - 16;

const char* const kKeyNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

IRECT FaderCol(int i) { const float x = kFaderL + i * (kFaderColW + kFaderGap); return IRECT(x, kRow1T + 56, x + kFaderColW, kRow1B - 8); }
IRECT RangeCol(int i) { const float x = kRangeL + i * (kRangeColW + kRangeGap); return IRECT(x, kRow1T + 56, x + kRangeColW, kRow1B - 8); }
IRECT RhythmCard(int i) { const float w = (kRhyR - kPad - 40 - 3 * 14) / 4; const float x = kPad + 20 + i * (w + 14); return IRECT(x, kCardT, x + w, kCardB); }
IRECT VhCard(int i) { const float w = (kRight - kVhL - 40 - 14) / 2; const float x = kVhL + 20 + i * (w + 14); return IRECT(x, kCardT, x + w, kCardB); }
IRECT LfoCard(int i) { const float w = (kRight - kPad - 40 - 3 * 14) / 4; const float x = kPad + 20 + i * (w + 14); return IRECT(x, kLfoCardT, x + w, kLfoCardB); }

void Title(IGraphics& g, float x, float y, const char* s) { g.DrawText(Txt(g, 14.f, kInkDim, kBold, EAlign::Near), s, IRECT(x, y, x + 400, y + 26)); }
void Hint(IGraphics& g, float x, float y, float w, const std::string& s) { Label(g, s, IRECT(x, y, x + w, y + 26), 14.f, kInkDim, kRegular); }

std::string Pct(int v) { return std::to_string(v) + "%"; }

// ---------------------------------------------------------------- a toggle button bound to a parameter

class ParamBtn : public IControl {
public:
  ParamBtn(const IRECT& r, int param, const char* label) : IControl(r, param), mLabel(label) {}
  void Draw(IGraphics& g) override {
    const bool on = GetParam() && GetParam()->Bool();
    Card(g, mRECT, on ? kGreenDark : (mMouseIsOver ? kCream : kCard), on ? kGreenDark : kPanelLine, 8.f);
    g.DrawText(Fit(g, Txt(g, 16.f, on ? kCream : kInk, on ? kBold : kSemi), mLabel.c_str(), mRECT.W() - 12), mLabel.c_str(), mRECT);
  }
  void OnMouseDown(float, float, const IMouseMod&) override { SetValueFromUserInput(GetParam()->Bool() ? 0.0 : 1.0); }
  void OnMouseDblClick(float x, float y, const IMouseMod& m) override { OnMouseDown(x, y, m); }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  std::string mLabel;
};

// ---------------------------------------------------------------- faders

// A note fader (the chance its note is picked) or a range fader (Low, High). Click or drag to set it;
// double-click: back to the default.
class Fader : public IControl {
public:
  Fader(MeloddityPlugin& p, const IRECT& col, int param, int index) : IControl(col, param), mP(p), mIndex(index) {}

  void Draw(IGraphics& g) override {
    const IParam* prm = GetParam();
    const bool note = mIndex >= 0;
    const int key = mP.GetParam(kParamKey)->Int();
    if (note) {
      // light: this fader's note is sounding
      const auto now = mP.NowShown();
      const bool lit = now.playing && !now.rest && now.pitch >= 0 && (((now.pitch - mP.Transposed() * mP.GetParam(kParamTranspose)->Bool() - key) % 12 + 12) % 12) == mIndex;
      const float cx = mRECT.MW(), cy = mRECT.T + 8;
      if (lit) g.FillCircle(IColor(90, 76, 196, 106), cx, cy, 13.f);
      g.FillCircle(lit ? kLedOn : kLedOff, cx, cy, 7.f);
    }
    const IRECT body = Body();
    const bool inScale = !note || mel::InScale(mP.GetParam(kParamScale)->Int(), mIndex);
    Card(g, body, inScale ? kCard : kOffScale, kPanelLine, 7.f);
    const IRECT track(body.MW() - 4, body.T + 12, body.MW() + 4, body.B - 12);
    g.FillRoundRect(kTrack, track, 4.f);
    const float y = track.B - (float)prm->GetNormalized() * track.H();
    g.FillRoundRect(note ? kGreen : kTan, IRECT(track.L, y, track.R, track.B), 4.f);
    const IRECT cap(body.L + 6, y - 9, body.R - 6, y + 9);
    g.FillRoundRect(kInk, cap, 4.f);
    g.FillRect(IColor(255, 159, 181, 159), IRECT(cap.L + 3, cap.MH() - 1, cap.R - 3, cap.MH() + 1));
    // name and value
    std::string name, value;
    if (note) { name = kKeyNames[(key + mIndex) % 12]; value = Pct(prm->Int()); }
    else { name = GetParamIdx() == kParamLow ? "Low" : "High"; WDL_String s; prm->GetDisplay(s); value = s.Get(); }
    g.DrawText(Txt(g, 18.f, kInk, kBold), name.c_str(), IRECT(mRECT.L, body.B + 6, mRECT.R, body.B + 32));
    g.DrawText(Txt(g, 15.f, kInkSoft, kSemi), value.c_str(), IRECT(mRECT.L, body.B + 32, mRECT.R, body.B + 56));
  }
  bool IsDirty() override {
    const auto now = mP.NowShown();
    char k[96]; std::snprintf(k, sizeof k, "%d %d %d %d %d %d", mP.GetParam(kParamKey)->Int(), mP.GetParam(kParamScale)->Int(),
      now.playing && !now.rest ? now.pitch : -1, mP.Transposed(), (int)mP.GetParam(kParamTranspose)->Bool(), GetParam()->Int());
    if (mLast != k) { mLast = k; return true; }
    return IControl::IsDirty();
  }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override { SetFromY(y); }
  void OnMouseDrag(float x, float y, float, float, const IMouseMod&) override { SetFromY(y); }
  void OnMouseDblClick(float, float, const IMouseMod&) override { SetValueToDefault(); }
private:
  IRECT Body() const { return IRECT(mRECT.MW() - 22, kFaderT, mRECT.MW() + 22, kFaderB); }
  void SetFromY(float y) {
    const IRECT b = Body();
    const float t = b.T + 12, bt = b.B - 12;
    SetValueFromUserInput(std::clamp((double)(bt - y) / (bt - t), 0.0, 1.0));
  }
  MeloddityPlugin& mP;
  int mIndex;
  std::string mLast;
};

// ---------------------------------------------------------------- knobs

// A knob with its name, value and hint; drag up or down (Shift: finer), double-click for the default. The LFO
// square shows whether the knob's LFO is on; while the song plays, a light dot shows where the LFO has moved it.
class Knob : public IControl {
public:
  Knob(MeloddityPlugin& p, const IRECT& r, int param, const char* name, const char* hint1, const char* hint2,
       std::function<std::string(const IParam&)> text, int lfo, bool bipolar)
  : IControl(r, param), mP(p), mName(name), mHint1(hint1), mHint2(hint2), mText(std::move(text)), mLfo(lfo), mBipolar(bipolar) {}

  void Draw(IGraphics& g) override {
    const IParam& prm = *GetParam();
    g.DrawText(Fit(g, Txt(g, 18.f, kInk, kBold), mName.c_str(), mRECT.W() - 16), mName.c_str(), IRECT(mRECT.L, mRECT.T + 8, mRECT.R, mRECT.T + 36));
    const float cx = mRECT.MW(), cy = mRECT.T + 88, r = 40;
    // the ring: travel, and the value from the start (or the middle)
    const float a0 = -135.f, a1 = 135.f;
    const float v = (float)prm.GetNormalized();
    const float av = a0 + v * (a1 - a0), aFrom = mBipolar ? 0.f : a0;
    g.DrawArc(kTrack, cx, cy, r + 9, a0, a1, nullptr, 5.f);
    if (std::fabs(av - aFrom) > 0.5f) g.DrawArc(kGreen, cx, cy, r + 9, std::min(aFrom, av), std::max(aFrom, av), nullptr, 5.f);
    // the knob
    const IRECT kr(cx - r, cy - r, cx + r, cy + r);
    g.PathEllipse(kr);
    g.PathFill(IPattern::CreateRadialGradient(cx - r * 0.25f, cy - r * 0.3f, r * 1.3f, { { kCard, 0.f }, { kKnobLo, 1.f } }));
    g.DrawCircle(kGreen, cx, cy, r, nullptr, 2.5f);
    const float rad = (av - 90.f) * (float)M_PI / 180.f;
    g.DrawLine(kInk, cx + std::cos(rad) * r * 0.25f, cy + std::sin(rad) * r * 0.25f, cx + std::cos(rad) * (r - 7), cy + std::sin(rad) * (r - 7), nullptr, 5.f);
    // where the LFO has the knob now
    if (mLfo >= 0 && LfoOn() && mP.NowShown().playing) {
      const double m = mP.ModKnob(mLfo);
      const double mn = prm.ToNormalized(mLfo == mel::kTNoteValue ? m : m);
      const float am = a0 + (float)std::clamp(mn, 0.0, 1.0) * (a1 - a0), rm = (am - 90.f) * (float)M_PI / 180.f;
      g.FillCircle(kGreenDark, cx + std::cos(rm) * (r + 9), cy + std::sin(rm) * (r + 9), 7.f);
      g.FillCircle(kGreenLight, cx + std::cos(rm) * (r + 9), cy + std::sin(rm) * (r + 9), 5.f);
    }
    const std::string val = mText(prm);
    g.DrawText(Fit(g, Txt(g, 18.f, kInk, kBold), val.c_str(), mRECT.W() - 16), val.c_str(), IRECT(mRECT.L, cy + r + 12, mRECT.R, cy + r + 38));
    Label(g, mHint1, IRECT(mRECT.L + 8, cy + r + 39, mRECT.R - 8, cy + r + 58), 13.f, kInkDim, kRegular, EAlign::Center);
    Label(g, mHint2, IRECT(mRECT.L + 8, cy + r + 57, mRECT.R - 8, cy + r + 76), 13.f, kInkDim, kRegular, EAlign::Center);
    if (mLfo >= 0) {
      const bool on = LfoOn();
      const IRECT tr(cx - 26, mRECT.B - 26, cx + 26, mRECT.B - 8);
      g.DrawText(Txt(g, 13.f, kInkDim, kSemi, EAlign::Near), "LFO", IRECT(tr.L, tr.T, tr.L + 34, tr.B));
      const IRECT sq(tr.R - 15, tr.MH() - 7, tr.R + 1, tr.MH() + 9);
      if (on) g.FillRoundRect(kGreen, sq, 2.f);
      g.DrawRoundRect(kGreen, sq, 2.f, nullptr, 1.5f);
    }
  }
  bool IsDirty() override {
    char k[64];
    const bool live = mLfo >= 0 && LfoOn() && mP.NowShown().playing;
    std::snprintf(k, sizeof k, "%d %d %.3f", (int)LfoOn(), (int)live, live ? mP.ModKnob(mLfo) : 0.0);
    if (mLast != k) { mLast = k; return true; }
    return IControl::IsDirty();
  }
  void OnMouseDown(float, float y, const IMouseMod&) override { mStartY = y; mStartV = GetValue(); }
  void OnMouseDrag(float, float y, float, float, const IMouseMod& mod) override {
    const double v = std::clamp(mStartV + (mStartY - y) / (mod.S ? 1000.0 : 200.0), 0.0, 1.0);
    SetValueFromUserInput(GetParam()->ToNormalized(GetParam()->FromNormalized(v)));
  }
  void OnMouseDblClick(float, float, const IMouseMod&) override { SetValueToDefault(); }
  void OnMouseWheel(float, float, const IMouseMod& mod, float d) override {
    SetValueFromUserInput(std::clamp(GetValue() + d * (mod.S ? 0.002 : 0.01), 0.0, 1.0));
  }
private:
  bool LfoOn() const { return mLfo >= 0 && mP.GetParam(LfoParam(mLfo, kLfoOn))->Bool() && mP.GetParam(LfoParam(mLfo, kLfoAmount))->Int() != 0; }
  MeloddityPlugin& mP;
  std::string mName, mHint1, mHint2;
  std::function<std::string(const IParam&)> mText;
  int mLfo; bool mBipolar;
  float mStartY = 0; double mStartV = 0;
  std::string mLast;
};

// ---------------------------------------------------------------- pattern length: type it, or drag on it

class LengthBox : public IControl {
public:
  LengthBox(const IRECT& r) : IControl(r, kParamLength) {
    DisablePrompt(false);
    // The Mac's text field takes its font from this text: it must be one the editor loaded (the default,
    // Roboto, isn't, and a text field asking for it crashed the plug-in in Logic).
    IText t(24.f * kEmToNvg, kInk, kBold, EAlign::Center, EVAlign::Middle);
    t.mTextEntryBGColor = kCard;
    t.mTextEntryFGColor = kInk;
    SetText(t);
  }
  void Draw(IGraphics& g) override {
    Card(g, mRECT, mMouseIsOver ? kCream : kCard, kGreen, 7.f);
    g.DrawRoundRect(kGreen, mRECT.GetPadded(-1.5f), 7.f, nullptr, 3.f);
    g.DrawText(Txt(g, 24.f, kInk, kBold), std::to_string(GetParam()->Int()).c_str(), mRECT);
  }
  void OnMouseDown(float, float y, const IMouseMod&) override { mStartY = y; mStart = GetParam()->Int(); mDragged = false; }
  void OnMouseDrag(float, float y, float, float, const IMouseMod& mod) override {
    const int d = (int)std::lround((mStartY - y) / (mod.S ? 24.f : 6.f));
    if (d != 0) mDragged = true;
    const int v = std::clamp(mStart + d, mel::kMinLen, mel::kMaxLen);
    SetValueFromUserInput(GetParam()->ToNormalized(v));
  }
  void OnMouseUp(float, float, const IMouseMod&) override { if (!mDragged) PromptUserInput(0); }   // a click: type a number
  void OnMouseDblClick(float, float, const IMouseMod&) override { PromptUserInput(0); }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  float mStartY = 0; int mStart = 16; bool mDragged = false;
};

// ---------------------------------------------------------------- an LFO's rate: a list when synced, Hz when free

class RateCell : public IControl {
public:
  RateCell(MeloddityPlugin& p, const IRECT& r, int lfo) : IControl(r), mP(p), mLfo(lfo) {}
  void Draw(IGraphics& g) override {
    Card(g, mRECT, mMouseIsOver ? kCream : kCard, kPanelLine, 7.f);
    const float capH = mRECT.H() * 0.42f;
    Label(g, Sync() ? "Rate (sync)" : "Rate (free)", IRECT(mRECT.L + 10, mRECT.T + 3, mRECT.R - 8, mRECT.T + capH), 13.f, kInkDim, kSemi);
    IRECT vr(mRECT.L + 10, mRECT.T + capH - 2, mRECT.R - 8, mRECT.B - 4);
    if (Sync()) { const float ax = mRECT.R - 14, ay = vr.MH(); g.FillTriangle(kInkSoft, ax - 5, ay - 3, ax + 5, ay - 3, ax, ay + 3); vr.R -= 16; }
    Label(g, Text(), vr, 17.f, kInk, kBold);
  }
  bool IsDirty() override { const std::string k = Text() + (Sync() ? "s" : "f") + (mMouseIsOver ? "o" : ""); if (k != mLast) { mLast = k; return true; } return IControl::IsDirty(); }
  void OnMouseDown(float, float y, const IMouseMod&) override {
    if (Sync()) {
      mMenu.Clear();
      const int cur = mP.GetParam(LfoParam(mLfo, kLfoSyncRate))->Int();
      for (int i = 0; i < mel::kNumSyncRates; i++) { auto* it = mMenu.AddItem(mel::SyncRateName(i)); if (i == cur) it->SetChecked(true); }
      GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
      return;
    }
    mStartY = y; mStartN = mP.GetParam(LfoParam(mLfo, kLfoHz))->GetNormalized();
  }
  void OnMouseDrag(float, float y, float, float, const IMouseMod& mod) override {
    if (Sync()) return;
    const IParam* hz = mP.GetParam(LfoParam(mLfo, kLfoHz));
    const double n = std::clamp(mStartN + (mStartY - y) / (mod.S ? 1200.0 : 240.0), 0.0, 1.0);
    mP.SetFromUI(LfoParam(mLfo, kLfoHz), hz->Constrain(hz->FromNormalized(n)));
    SetDirty(false);
  }
  void OnMouseDblClick(float, float, const IMouseMod&) override {
    if (Sync()) return;
    mP.SetFromUI(LfoParam(mLfo, kLfoHz), mP.GetParam(LfoParam(mLfo, kLfoHz))->GetDefault());
    SetDirty(false);
  }
  void OnPopupMenuSelection(IPopupMenu* menu, int) override {
    if (menu && menu->GetChosenItemIdx() >= 0) mP.SetFromUI(LfoParam(mLfo, kLfoSyncRate), menu->GetChosenItemIdx());
    SetDirty(false);
  }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
private:
  bool Sync() const { return mP.GetParam(LfoParam(mLfo, kLfoSync))->Bool(); }
  std::string Text() const {
    if (Sync()) return mel::SyncRateName(mP.GetParam(LfoParam(mLfo, kLfoSyncRate))->Int());
    char b[32]; std::snprintf(b, sizeof b, "%.2f Hz", mP.GetParam(LfoParam(mLfo, kLfoHz))->Value()); return b;
  }
  MeloddityPlugin& mP; int mLfo; IPopupMenu mMenu; float mStartY = 0; double mStartN = 0; std::string mLast;
};

// ---------------------------------------------------------------- Sync / Free switch

class SyncSwitch : public IControl {
public:
  SyncSwitch(const IRECT& r, int param) : IControl(r, param) {}
  void Draw(IGraphics& g) override {
    const bool sync = GetParam()->Bool();
    Card(g, mRECT, kCard, kPanelLine, 7.f);
    const IRECT a = mRECT.GetFromLeft(mRECT.W() / 2), b = mRECT.GetFromRight(mRECT.W() / 2);
    g.FillRoundRect(kGreen, (sync ? a : b).GetPadded(-2.f), 6.f);
    g.DrawText(Txt(g, 15.f, sync ? kCream : kInk, sync ? kBold : kSemi), "Sync", a);
    g.DrawText(Txt(g, 15.f, sync ? kInk : kCream, sync ? kSemi : kBold), "Free", b);
  }
  void OnMouseDown(float x, float, const IMouseMod&) override { SetValueFromUserInput(x < mRECT.MW() ? 1.0 : 0.0); }
};

} // namespace

// ---------------------------------------------------------------- build

void BuildUI(IGraphics* g, MeloddityPlugin& p)
{
  g->LoadFont(kRegular, FONT_REGULAR_FN);
  g->LoadFont(kSemi, FONT_SEMIBOLD_FN);
  g->LoadFont(kBold, FONT_BOLD_FN);
  // iPlug2's default font name, mapped to Titillium, so nothing that falls back to the default can ask for a font
  // that isn't loaded (on the Mac that crashes)
  g->LoadFont(DEFAULT_FONT, FONT_REGULAR_FN);
  g->EnableMouseOver(true);
  g->EnableTooltips(true);

  // ---- everything that doesn't change: background, header, sections, cards, titles
  g->AttachControl(new DrawFn(IRECT(0, 0, PLUG_WIDTH, PLUG_HEIGHT), [](IGraphics& gr, const IRECT& r) {
    gr.FillRect(kBg, r);
    gr.FillRect(kHead, r.GetFromTop(kHeaderH));
    gr.DrawLine(kHeadLine, 0, kHeaderH, r.R, kHeaderH, nullptr, 1.5f);
    gr.FillCircle(kCream, kPad + 10, kHeaderH / 2, 9);
    IRECT b;
    const IText t1 = Txt(gr, 30.f, kCream, kBold, EAlign::Near), t2 = Txt(gr, 30.f, kGreenLight, kBold, EAlign::Near);
    const float w1 = gr.MeasureText(t1, "Mel|", b) - gr.MeasureText(t1, "|", b);
    const float w2 = gr.MeasureText(t2, "odd|", b) - gr.MeasureText(t2, "|", b);
    const float x0 = kPad + 30;
    gr.DrawText(t1, "Mel", IRECT(x0, 0, x0 + 200, kHeaderH));
    gr.DrawText(t2, "odd", IRECT(x0 + w1, 0, x0 + w1 + 200, kHeaderH));
    gr.DrawText(t1, "ity", IRECT(x0 + w1 + w2, 0, x0 + w1 + w2 + 200, kHeaderH));

    // sections
    Card(gr, IRECT(kPad, kRow1T, kMelR, kRow1B), kPanel);
    Card(gr, IRECT(kKeyL, kRow1T, kRight, kRow1B), kPanel);
    Card(gr, IRECT(kPad, kRow2T, kRight, kRow2B), kPanel);
    Card(gr, IRECT(kPad, kRow3T, kRhyR, kRow3B), kPanel);
    Card(gr, IRECT(kVhL, kRow3T, kRight, kRow3B), kPanel);
    Card(gr, IRECT(kPad, kRow4T, kRight, kRow4B), kPanel);

    Title(gr, kPad + 20, kRow1T + 16, "MELODY");
    Hint(gr, kPad + 110, kRow1T + 16, 560, "fader = chance of that note \xC2\xB7 faders start at the key\xE2\x80\x99s root \xC2\xB7 lit = sounding now");
    gr.DrawLine(kPanelLine, kRangeL - 20, kRow1T + 56, kRangeL - 20, kRow1B - 16, nullptr, 1.5f);
    Title(gr, kRangeL, kRow1T + 52, "RANGE");
    Title(gr, kKeyL + 20, kRow1T + 16, "KEY");

    Title(gr, kPad + 20, kRow2T + 35, "PATTERN");
    Label(gr, "Length (2\xE2\x80\x93" "64)", IRECT(kPad + 130, kRow2T + 35, kPad + 260, kRow2T + 61), 15.f, kInkDim, kSemi);
    Label(gr, "16ths \xC2\xB7 type a number or drag on it", IRECT(kPad + 386, kRow2T + 24, kPad + 640, kRow2T + 48), 13.f, kInkDim, kRegular);
    Label(gr, "the same dice replay each loop", IRECT(kPad + 386, kRow2T + 48, kPad + 640, kRow2T + 72), 13.f, kInkDim, kRegular);
    gr.DrawLine(kPanelLine, kPad + 660, kRow2T + 16, kPad + 660, kRow2B - 16, nullptr, 1.5f);
    Title(gr, kPad + 684, kRow2T + 35, "NOW PLAYING");

    Title(gr, kPad + 20, kRow3T + 16, "RHYTHM");
    Title(gr, kVhL + 20, kRow3T + 16, "VELOCITY & HARMONY");
    for (int i = 0; i < 4; i++) Card(gr, RhythmCard(i));
    for (int i = 0; i < 2; i++) Card(gr, VhCard(i));

    Title(gr, kPad + 20, kRow4T + 16, "LFOS");
    Hint(gr, kPad + 90, kRow4T + 16, 760, "each LFO moves one rhythm knob \xC2\xB7 Sync follows the host tempo, Free runs in Hz");
    static const char* const kDest[4] = { "Note value", "Variation", "Legato", "Rest" };
    for (int i = 0; i < 4; i++) {
      const IRECT c = LfoCard(i);
      Card(gr, c);
      const IRECT n(c.L + 14, c.T + 14, c.L + 44, c.T + 44);
      gr.FillRoundRect(kGreen, n, 5.f);
      gr.DrawText(Txt(gr, 16.f, kCream, kBold), std::to_string(i + 1).c_str(), n);
      Label(gr, kDest[i], IRECT(c.L + 56, c.T + 14, c.R - 100, c.T + 44), 18.f, kInk, kBold);
    }
  }));

  // ---- header: out channel, dice all, window size, Drag MIDI
  const float hT = 18, hB = 62;
  g->AttachControl((new Btn(IRECT(kRight - 790, hT, kRight - 650, hB), [&p]() { return "Out ch " + std::to_string(p.GetParam(kParamChannel)->Int()); }, nullptr, nullptr, Btn::kHeadBtn))
    ->Menu([&p](IPopupMenu& m) { for (int c = 1; c <= 16; c++) { auto* it = m.AddItem(("Channel " + std::to_string(c)).c_str()); if (c == p.GetParam(kParamChannel)->Int()) it->SetChecked(true); } },
           [&p](int i) { p.SetFromUI(kParamChannel, i + 1); }))->SetTooltip("The MIDI channel Meloddity's notes go out on");
  g->AttachControl((new Btn(IRECT(kRight - 640, hT, kRight - 490, hB), L("Dice all"), [&p](IControl*) { p.DiceAll(); }, nullptr, Btn::kCreamBtn))->Dice())
    ->SetTooltip("New melody, rhythm and LFO dice all at once");
  g->AttachControl((new Btn(IRECT(kRight - 480, hT, kRight - 350, hB), [&p]() { for (int i = 0; i < 4; i++) if (std::fabs(p.Scale() - kScales[i]) < 0.01f) return std::string("Window ") + kScaleNames[i]; return std::string("Window"); }, nullptr, nullptr, Btn::kHeadBtn))
    ->Menu([&p](IPopupMenu& m) { for (int i = 0; i < 4; i++) { auto* it = m.AddItem(kScaleNames[i]); if (std::fabs(p.Scale() - kScales[i]) < 0.01f) it->SetChecked(true); } },
           [&p](int i) { p.SetScale(kScales[i]); }));
  auto* drag = new Btn(IRECT(kRight - 336, hT, kRight - 116, hB), L("Drag MIDI"), nullptr, nullptr, Btn::kCreamBtn);
  drag->Down([&p](IControl* c, const IMouseMod&) {
    const std::string path = p.TempMidiPath();
    if (p.WriteMidiFile(path.c_str())) c->GetUI()->InitiateExternalFileDragDrop(path.c_str(), c->GetRECT());
  });
  drag->SetTooltip("Drag into a track: a MIDI clip of what Meloddity plays from the start of the song");
  g->AttachControl(drag);
  g->AttachControl((new Btn(IRECT(kRight - 110, hT, kRight, hB), [&p]() { return std::to_string(p.mExportBars) + (p.mExportBars == 1 ? " bar" : " bars"); }, nullptr, nullptr, Btn::kCreamBtn))
    ->Menu([&p](IPopupMenu& m) { for (int b : { 1, 2, 4, 8, 16 }) { auto* it = m.AddItem((std::to_string(b) + (b == 1 ? " bar" : " bars")).c_str()); if (b == p.mExportBars) it->SetChecked(true); } },
           [&p](int i) { static const int k[5] = { 1, 2, 4, 8, 16 }; p.mExportBars = k[std::clamp(i, 0, 4)]; }));

  // ---- melody
  g->AttachControl((new Btn(IRECT(kMelR - 20 - 200, kRow1T + 10, kMelR - 20, kRow1T + 50), L("Dice melody"), [&p](IControl*) { p.DiceMelody(); }, nullptr, Btn::kDiceBtn))->Dice())
    ->SetTooltip("New melody: the faders and range get new settings, and the notes are rolled again");
  g->AttachControl(new ParamBtn(IRECT(kMelR - 20 - 200 - 140, kRow1T + 10, kMelR - 20 - 210, kRow1T + 50), kParamMelRealtime, "Realtime"))
    ->SetTooltip("Realtime: new melody dice every time round the loop");
  for (int i = 0; i < 12; i++) g->AttachControl(new Fader(p, FaderCol(i), kParamProb0 + i, i));
  g->AttachControl(new Fader(p, RangeCol(0), kParamLow, -1));
  g->AttachControl(new Fader(p, RangeCol(1), kParamHigh, -1));

  // ---- key
  const float kx0 = kKeyL + 20, kx1 = kRight - 20;
  g->AttachControl(new ParamCell(IRECT(kx0, kRow1T + 48, kx1, kRow1T + 98), kParamKey, "Key"));
  g->AttachControl(new ParamCell(IRECT(kx0, kRow1T + 106, kx1, kRow1T + 156), kParamScale, "Scale (for harmony)"));
  g->AttachControl(new ParamCell(IRECT(kx0, kRow1T + 164, kx0 + 118, kRow1T + 214), kParamTranspose, "Transpose", [](double v) { return std::string(v > 0.5 ? "On" : "Off"); }))
    ->SetTooltip("Transpose from keys: the key you play becomes the root");
  g->AttachControl(new ParamCell(IRECT(kx0 + 126, kRow1T + 164, kx1, kRow1T + 214), kParamTransposeCh, "From channel"));
  g->AttachControl(new DrawFn(IRECT(kx0, kRow1T + 222, kx1, kRow1B - 12), [&p](IGraphics& gr, const IRECT& r) {
    const bool on = p.GetParam(kParamTranspose)->Bool();
    const IRECT bar(r.L, r.T, r.R, r.T + 40);
    gr.FillRoundRect(on ? kGreen : kTrack, bar, 6.f);
    std::string v = "off";
    if (on) {
      const int t = p.Transposed(), root = (p.GetParam(kParamKey)->Int() + t + 12) % 12;
      char b[32]; std::snprintf(b, sizeof b, "%s%d (%s)", t > 0 ? "+" : (t < 0 ? "\xE2\x88\x92" : ""), std::abs(t), kKeyNames[root]); v = b;
    }
    Label(gr, "Transposed by", IRECT(bar.L + 10, bar.T, bar.R - 90, bar.B), 14.f, on ? kCream : kInkDim, kSemi);
    gr.DrawText(Txt(gr, 18.f, on ? kCream : kInkDim, kBold, EAlign::Far), v.c_str(), IRECT(bar.R - 110, bar.T, bar.R - 10, bar.B));
    Label(gr, "Play a key: the melody moves", IRECT(r.L, bar.B + 6, r.R, bar.B + 26), 13.f, kInkDim, kRegular);
    Label(gr, "so that key is the root.", IRECT(r.L, bar.B + 25, r.R, bar.B + 45), 13.f, kInkDim, kRegular);
  }, [&p]() { return std::to_string(p.GetParam(kParamTranspose)->Bool()) + " " + std::to_string(p.Transposed()) + " " + std::to_string(p.GetParam(kParamKey)->Int()); }));

  // ---- pattern
  g->AttachControl(new LengthBox(IRECT(kPad + 266, kRow2T + 22, kPad + 370, kRow2B - 22)))->SetTooltip("Pattern length in 16ths: click to type it, or drag up or down");
  g->AttachControl(new DrawFn(IRECT(kPad + 840, kRow2T + 10, kRight - 20, kRow2B - 10), [&p](IGraphics& gr, const IRECT& r) {
    const auto n = p.NowShown();
    const IRECT a(r.L, r.T + 4, r.L + 130, r.B - 4), h(r.L + 142, r.T + 4, r.L + 272, r.B - 4);
    const bool sounding = n.playing && !n.rest && n.pitch >= 0;
    gr.FillRoundRect(sounding ? kGreen : kTrack, a, 8.f);
    gr.DrawText(Txt(gr, 28.f, sounding ? kCream : kInkDim, kBold), sounding ? NoteName(n.pitch).c_str() : "\xE2\x80\x94", IRECT(a.L, a.T + 4, a.R, a.MH() + 8));
    std::string sub = !n.playing ? "stopped" : (n.rest ? "rest" : "note " + std::to_string(n.pitch) + " \xC2\xB7 vel " + std::to_string(n.velocity));
    gr.DrawText(Fit(gr, Txt(gr, 13.f, sounding ? kCream : kInkDim, kSemi), sub.c_str(), a.W() - 10), sub.c_str(), IRECT(a.L, a.MH() + 8, a.R, a.B - 4));
    const bool harm = sounding && n.harm >= 0;
    gr.FillRoundRect(harm ? kGreenPale : kPanel, h, 8.f);
    gr.DrawRoundRect(harm ? kGreen : kPanelLine, h.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
    gr.DrawText(Txt(gr, 28.f, harm ? kGreenDark : kInkOff, kBold), harm ? NoteName(n.harm).c_str() : "\xE2\x80\x94", IRECT(h.L, h.T + 4, h.R, h.MH() + 8));
    const std::string hs = harm ? "harmony \xC2\xB7 " + std::to_string(n.harm) : "harmony";
    gr.DrawText(Txt(gr, 13.f, harm ? kGreenDark : kInkOff, kSemi), hs.c_str(), IRECT(h.L, h.MH() + 8, h.R, h.B - 4));
    // tie and rest lights, and the step
    const float lx = r.R - 300, ly = r.MH() - 14;
    auto light = [&](float x, bool on, const char* s) {
      gr.FillCircle(on ? kLedOn : kTrack, x, ly, 7.f);
      gr.DrawText(Txt(gr, 15.f, kInkDim, kSemi, EAlign::Near), s, IRECT(x + 12, ly - 12, x + 80, ly + 12));
    };
    light(lx, n.playing && n.tied && !n.rest, "Tie");
    light(lx + 80, n.playing && n.rest, "Rest");
    char st[48];
    if (n.playing) std::snprintf(st, sizeof st, "Step %d / %d", n.step, p.GetParam(kParamLength)->Int());
    else std::snprintf(st, sizeof st, "%d steps", p.GetParam(kParamLength)->Int());
    gr.DrawText(Txt(gr, 18.f, kInk, kBold, EAlign::Far), st, IRECT(r.R - 200, r.MH() + 2, r.R, r.MH() + 30));
  }, [&p]() {
    const auto n = p.NowShown();
    char k[96]; std::snprintf(k, sizeof k, "%d %d %d %d %d %d %d %d", n.playing, n.pitch, n.harm, n.velocity, n.step, n.tied, n.rest, p.GetParam(kParamLength)->Int());
    return std::string(k);
  }));

  // ---- rhythm
  const float bT = kRow3T + 10, bB = kRow3T + 50;
  g->AttachControl((new Btn(IRECT(kRhyR - 20 - 200, bT, kRhyR - 20, bB), L("Dice rhythm"), [&p](IControl*) { p.DiceRhythm(); }, nullptr, Btn::kDiceBtn))->Dice())
    ->SetTooltip("New rhythm: the four rhythm knobs get new settings, and the lengths, rests and ties are rolled again");
  g->AttachControl(new ParamBtn(IRECT(kRhyR - 360, bT, kRhyR - 230, bB), kParamRhyRealtime, "Realtime"))->SetTooltip("Realtime: new rhythm dice every time round the loop");
  g->AttachControl(new ParamBtn(IRECT(kRhyR - 450, bT, kRhyR - 370, bB), kParamAllow32, "1/32"))->SetTooltip("Variation may pick 1/32 notes");
  g->AttachControl(new ParamBtn(IRECT(kRhyR - 570, bT, kRhyR - 460, bB), kParamTriplets, "Triplets"))->SetTooltip("Variation may pick triplets");
  auto knobArea = [](const IRECT& c) { return IRECT(c.L, c.T, c.R, c.B); };
  g->AttachControl(new Knob(p, knobArea(RhythmCard(0)), kParamNoteValue, "Note value", "base length", "of each note",
    [](const IParam& q) { return std::string(mel::NoteValueName(q.Int())); }, mel::kTNoteValue, false));
  g->AttachControl(new Knob(p, knobArea(RhythmCard(1)), kParamVariation, "Variation", "left: longer notes", "right: shorter \xC2\xB7 middle: off",
    [](const IParam& q) { const int v = q.Int(); if (v == 0) return std::string("Off"); return v > 0 ? "+" + Pct(v) + " shorter" : Pct(-v) + " longer"; }, mel::kTVariation, true));
  g->AttachControl(new Knob(p, knobArea(RhythmCard(2)), kParamLegato, "Legato", "chance a note ties", "into the next",
    [](const IParam& q) { return Pct(q.Int()); }, mel::kTLegato, false));
  g->AttachControl(new Knob(p, knobArea(RhythmCard(3)), kParamRest, "Rest", "chance a note", "becomes a rest",
    [](const IParam& q) { return Pct(q.Int()); }, mel::kTRest, false));

  // ---- velocity and harmony
  for (int i = 0; i < 2; i++) {
    const IRECT c = VhCard(i), k(c.L, c.T, c.R, c.B - 48), sub(c.L + 14, c.B - 48, c.R - 14, c.B - 10);
    if (i == 0) {
      g->AttachControl(new Knob(p, k, kParamVelVar, "Velocity variation", "random spread around", "the base velocity",
        [](const IParam& q) { return "\xC2\xB1" + std::to_string(q.Int()); }, -1, false));
      g->AttachControl(new ParamCell(sub, kParamVelocity, "Base velocity", nullptr, 3.f))->SetTooltip("Drag up or down; double-click for 100");
    } else {
      g->AttachControl(new Knob(p, k, kParamHarmony, "Harmony", "chance of a second", "note, in key",
        [](const IParam& q) { return Pct(q.Int()); }, -1, false));
      g->AttachControl((new Btn(sub, [&p]() {
          std::string s;
          for (int h = 0; h < mel::kNumHarm; h++) if (p.GetParam(kParamHarm0 + h)->Bool()) { if (!s.empty()) s += " \xC2\xB7 "; s += mel::HarmName(h); }
          return "Intervals: " + (s.empty() ? std::string("none") : s);
        }, nullptr, nullptr, Btn::kPanelBtn, 15.f))
        ->Menu([&p](IPopupMenu& m) { for (int h = 0; h < mel::kNumHarm; h++) { auto* it = m.AddItem((std::string(mel::HarmName(h)) + " above").c_str()); if (p.GetParam(kParamHarm0 + h)->Bool()) it->SetChecked(true); } },
               [&p](int i) { const int h = std::clamp(i, 0, mel::kNumHarm - 1); p.SetFromUI(kParamHarm0 + h, p.GetParam(kParamHarm0 + h)->Bool() ? 0.0 : 1.0); }))
        ->SetTooltip("Which intervals a harmony note can be (in the key's scale); one is picked at random each time");
    }
  }

  // ---- LFOs
  g->AttachControl((new Btn(IRECT(kRight - 20 - 190, kRow4T + 10, kRight - 20, kRow4T + 50), L("Dice LFOs"), [&p](IControl*) { p.DiceLfos(); }, nullptr, Btn::kDiceBtn))->Dice())
    ->SetTooltip("New shape, rate, amount and phase for all four LFOs (on or off stays as it is)");
  for (int l = 0; l < mel::kNumLfos; l++) {
    const IRECT c = LfoCard(l);
    g->AttachControl(new ParamBtn(IRECT(c.R - 84, c.T + 12, c.R - 14, c.T + 46), LfoParam(l, kLfoOn), "On"));
    g->AttachControl(new DrawFn(IRECT(c.L + 14, c.T + 54, c.R - 14, c.T + 102), [&p, l](IGraphics& gr, const IRECT& r) {
      gr.FillRoundRect(kWaveBg, r, 5.f);
      gr.DrawRoundRect(kTrack, r, 5.f, nullptr, 1.f);
      const mel::Settings s = p.Read();
      mel::Lfo L = s.lfo[l]; L.sync = 1; L.syncRate = mel::kR1Bar;   // draw two cycles, whatever the rate
      const bool on = s.lfo[l].on;
      const IColor col = on ? kGreen : kInkOff;
      const int n = 120;
      float px = 0, py = 0;
      for (int i = 0; i <= n; i++) {
        const double q = 8.0 * i / n;
        const float x = r.L + 8 + (r.W() - 16) * i / n;
        const float y = r.MH() - (float)mel::LfoValue(L, l, s.lfoSeed, q, 120) * (r.H() / 2 - 7);
        if (i) gr.DrawLine(col, px, py, x, y, nullptr, 2.f);
        px = x; py = y;
      }
      if (on && p.NowShown().playing) {
        const float y = r.MH() - (float)p.LfoNow(l) * (r.H() / 2 - 7);
        gr.FillCircle(kGreenDark, r.R - 8, y, 6.f);
        gr.FillCircle(kGreenLight, r.R - 8, y, 4.f);
      }
    }, [&p, l]() {
      char k[96]; const bool live = p.NowShown().playing && p.GetParam(LfoParam(l, kLfoOn))->Bool();
      std::snprintf(k, sizeof k, "%d %d %d %d %.2f", p.GetParam(LfoParam(l, kLfoOn))->Bool(), p.GetParam(LfoParam(l, kLfoShape))->Int(),
                    p.GetParam(LfoParam(l, kLfoPhase))->Int(), p.Rev(), live ? p.LfoNow(l) : 9.0);
      return std::string(k);
    }));
    g->AttachControl(new SyncSwitch(IRECT(c.L + 14, c.T + 110, c.R - 14, c.T + 146), LfoParam(l, kLfoSync)));
    const float cw = (c.W() - 28 - 8) / 2;
    const IRECT c00(c.L + 14, c.T + 154, c.L + 14 + cw, c.T + 198), c01(c.R - 14 - cw, c.T + 154, c.R - 14, c.T + 198);
    const IRECT c10(c.L + 14, c.T + 204, c.L + 14 + cw, c.T + 248), c11(c.R - 14 - cw, c.T + 204, c.R - 14, c.T + 248);
    g->AttachControl(new ParamCell(c00, LfoParam(l, kLfoShape), "Shape"));
    g->AttachControl(new RateCell(p, c01, l));
    g->AttachControl(new ParamCell(c10, LfoParam(l, kLfoAmount), "Amount", [](double v) {
      const int a = (int)std::lround(v); return (a > 0 ? "+" : (a < 0 ? "\xE2\x88\x92" : "")) + std::to_string(std::abs(a)) + "%"; }, 2.f))
      ->SetTooltip("How far the LFO moves the knob, either way. Drag up or down; double-click for the default");
    g->AttachControl(new ParamCell(c11, LfoParam(l, kLfoPhase), "Phase", [](double v) { return std::to_string((int)std::lround(v)) + "\xC2\xB0"; }, 1.f))
      ->SetTooltip("Where in its cycle the LFO starts. Drag up or down");
  }
}

}} // namespace meloddity::ui
