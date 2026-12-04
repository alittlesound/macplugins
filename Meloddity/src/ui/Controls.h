// Meloddity - small controls shared by the editor (after Oddstep's, in Meloddity's colours)
// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <string>
#include <vector>
#include "IControl.h"
#include "IGraphicsPopupMenu.h"
#include "Theme.h"

namespace meloddity { namespace ui {
using namespace iplug;
using namespace iplug::igraphics;

// The text made smaller, if need be, so that s fits in maxW.
inline IText Fit(IGraphics& g, IText t, const char* s, float maxW)
{
  IRECT b;
  const float w = g.MeasureText(t, s, b);
  if (w > maxW && w > 0) t.mSize *= maxW / w;
  return t;
}

inline void Label(IGraphics& g, const std::string& s, const IRECT& r, float size, const IColor& c, const char* font = kSemi, EAlign a = EAlign::Near)
{
  g.DrawText(Fit(g, Txt(g, size, c, font, a), s.c_str(), r.W()), s.c_str(), r);
}

inline void DrawDice(IGraphics& g, const IRECT& r, const IColor& c)
{
  const float s = std::min(r.W(), r.H());
  const IRECT d = r.GetCentredInside(s, s);
  g.DrawRoundRect(c, d.GetPadded(-s * 0.1f), s * 0.2f, nullptr, 2.f);
  const float dot = s * 0.075f;
  g.FillCircle(c, d.L + s * 0.33f, d.T + s * 0.33f, dot);
  g.FillCircle(c, d.R - s * 0.33f, d.T + s * 0.33f, dot);
  g.FillCircle(c, d.L + s * 0.33f, d.B - s * 0.33f, dot);
  g.FillCircle(c, d.R - s * 0.33f, d.B - s * 0.33f, dot);
}

inline std::string NoteName(int n)
{
  static const char* const k[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
  n = std::max(0, std::min(127, n));
  return std::string(k[n % 12]) + std::to_string(n / 12 - 2);   // Logic and Live: middle C (60) is C3
}

inline void Card(IGraphics& g, const IRECT& r, const IColor& fill = kCard, const IColor& line = kPanelLine, float radius = 8.f)
{
  g.FillRoundRect(fill, r, radius);
  g.DrawRoundRect(line, r.GetPadded(-0.75f), radius, nullptr, 1.5f);
}

// Draws whatever the function draws; redrawn when the key changes.
class DrawFn : public IControl {
public:
  DrawFn(const IRECT& r, std::function<void(IGraphics&, const IRECT&)> draw, std::function<std::string()> key = nullptr)
  : IControl(r), mDraw(std::move(draw)), mKey(std::move(key)) { mIgnoreMouse = true; }
  void Draw(IGraphics& g) override { mDraw(g, mRECT); }
  bool IsDirty() override {
    if (mKey) { std::string k = mKey(); if (k != mLast) { mLast = std::move(k); return true; } }
    return IControl::IsDirty();
  }
private:
  std::function<void(IGraphics&, const IRECT&)> mDraw;
  std::function<std::string()> mKey;
  std::string mLast;
};

// A button. Styles: on a panel (cream card; dark green when on), a dice button on a panel (cream, flashing dark
// green each time it is pressed), in the header (green), and the header's cream one (Drag MIDI, Dice all).
// A menu button builds its menu when clicked.
class Btn : public IControl {
public:
  enum Style { kPanelBtn, kGreenBtn, kHeadBtn, kCreamBtn, kDiceBtn };
  Btn(const IRECT& r, std::function<std::string()> label, std::function<void(IControl*)> action,
      std::function<bool()> isOn = nullptr, Style style = kPanelBtn, float size = 16.f)
  : IControl(r), mLabel(std::move(label)), mAction(std::move(action)), mIsOn(std::move(isOn)), mStyle(style), mSize(size) {}

  Btn* Menu(std::function<void(IPopupMenu&)> build, std::function<void(int)> chosen) { mBuild = std::move(build); mChosen = std::move(chosen); return this; }
  Btn* Dice() { mDice = true; return this; }
  Btn* Down(std::function<void(IControl*, const IMouseMod&)> f) { mDown = std::move(f); return this; }

  void Draw(IGraphics& g) override {
    const bool on = (mIsOn && mIsOn()) || Flashing();
    IColor fill = kCard, line = kPanelLine, fg = kInk;
    switch (mStyle) {
    case kDiceBtn: if (on) { fill = kGreenDark; line = kGreenDark; fg = kCream; } else if (mMouseIsOver) fill = kCream; break;
    case kPanelBtn: if (on) { fill = kGreenDark; line = kGreenDark; fg = kCream; } else if (mMouseIsOver) fill = kCream; break;
    case kGreenBtn: fill = mMouseIsOver ? kGreenDark : kGreen; line = kGreenDark; fg = kCream; break;
    case kHeadBtn: fill = mMouseIsOver ? kGreenDark : kHeadBtn; line = kHeadBtnLine; fg = kCream; break;
    case kCreamBtn: fill = mMouseIsOver ? kCreamBtn : kCream; line = kCream; fg = kGreenDark; break;
    }
    g.FillRoundRect(fill, mRECT, 8.f);
    g.DrawRoundRect(line, mRECT.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
    IRECT tr = mRECT;
    const std::string t = Text();
    if (mDice) {
      const float s = std::min(24.f, mRECT.H() - 14.f);
      const IRECT ir = t.empty() ? mRECT.GetCentredInside(s, s) : IRECT(mRECT.L + 14, mRECT.MH() - s / 2, mRECT.L + 14 + s, mRECT.MH() + s / 2);
      DrawDice(g, ir, mStyle == kDiceBtn && !on ? kGreen : fg);
      tr.L = ir.R + 2;
    }
    if (mBuild) {   // a menu: small arrow on the right (the font has no arrow glyph)
      const float ax = mRECT.R - 16, ay = mRECT.MH();
      g.FillTriangle(fg, ax - 5, ay - 3, ax + 5, ay - 3, ax, ay + 3);
      tr.R -= 18;
    }
    if (!t.empty()) g.DrawText(Fit(g, Txt(g, mSize, fg, mStyle == kPanelBtn && !on ? kSemi : kBold), t.c_str(), tr.W() - 14), t.c_str(), tr);
  }
  bool IsDirty() override {
    const std::string k = Text() + ((mIsOn && mIsOn()) ? "1" : "0") + (Flashing() ? "f" : "");
    if (k != mLast) { mLast = k; return true; }
    return IControl::IsDirty();
  }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    if (mDown) { mDown(this, mod); return; }
    if (mBuild) {
      mMenu.Clear();
      mBuild(mMenu);
      GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
      return;
    }
    if (mAction) mAction(this);
    if (mStyle == kDiceBtn) mFlashUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
    SetDirty(false);
  }
  void OnPopupMenuSelection(IPopupMenu* menu, int) override {
    if (menu && mChosen && menu->GetChosenItemIdx() >= 0) mChosen(menu->GetChosenItemIdx());
    SetDirty(false);
  }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }

private:
  std::string Text() const { return mLabel ? mLabel() : std::string(); }
  bool Flashing() const { return std::chrono::steady_clock::now() < mFlashUntil; }
  std::chrono::steady_clock::time_point mFlashUntil {};
  std::function<std::string()> mLabel;
  std::function<void(IControl*)> mAction;
  std::function<bool()> mIsOn;
  std::function<void(IControl*, const IMouseMod&)> mDown;
  std::function<void(IPopupMenu&)> mBuild;
  std::function<void(int)> mChosen;
  IPopupMenu mMenu;
  Style mStyle;
  float mSize;
  bool mDice = false;
  std::string mLast;
};

// A fixed label as a std::function, for Btn.
inline std::function<std::string()> L(const char* s) { const std::string str(s); return [str]() { return str; }; }

// A parameter shown as a small cell: a caption over its value. An on/off parameter toggles when clicked, a list
// opens a menu, a number changes when dragged up or down (Shift: finer). Double-click: back to the default.
class ParamCell : public IControl {
public:
  ParamCell(const IRECT& r, int paramIdx, const char* caption, std::function<std::string(double)> text = nullptr, float pixelsPerStep = 0)
  : IControl(r, paramIdx), mCaption(caption), mText(std::move(text)), mPxPerStep(pixelsPerStep) {}

  void Draw(IGraphics& g) override {
    const IParam* p = GetParam();
    const bool toggle = p && p->Type() == IParam::kTypeBool;
    const bool on = toggle && p->Bool();
    Card(g, mRECT, on ? kGreenDark : (mMouseIsOver ? kCream : kCard), on ? kGreenDark : kPanelLine, 7.f);
    const float capH = mRECT.H() * 0.42f;
    Label(g, mCaption, IRECT(mRECT.L + 10, mRECT.T + 3, mRECT.R - 8, mRECT.T + capH), 13.f, on ? kCream : kInkDim, kSemi);
    IRECT vr(mRECT.L + 10, mRECT.T + capH - 2, mRECT.R - 8, mRECT.B - 4);
    if (Menu()) { const float ax = mRECT.R - 14, ay = vr.MH(); g.FillTriangle(kInkSoft, ax - 5, ay - 3, ax + 5, ay - 3, ax, ay + 3); vr.R -= 16; }
    Label(g, Value(), vr, 17.f, on ? kCream : kInk, kBold);
  }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    const IParam* p = GetParam();
    if (!p) return;
    mDragged = false; mStartY = y; mStartV = p->Value();
    if (p->Type() == IParam::kTypeBool) { SetValueFromUserInput(p->Bool() ? 0.0 : 1.0); return; }
    if (Menu()) {
      mMenu.Clear();
      for (int i = 0; i < p->NDisplayTexts(); i++) {
        const double v = p->GetMin() + i;
        WDL_String s; p->GetDisplay(v, false, s);
        auto* it = mMenu.AddItem(s.Get());
        if (p->Int() == (int)v) it->SetChecked(true);
      }
      GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
    }
  }
  void OnMouseDrag(float x, float y, float dX, float dY, const IMouseMod& mod) override {
    const IParam* p = GetParam();
    if (!p || Menu() || p->Type() == IParam::kTypeBool) return;
    mDragged = true;
    const double dy = mStartY - y;
    double v;
    if (mPxPerStep > 0) v = mStartV + std::round(dy / (mod.S ? mPxPerStep * 4 : mPxPerStep)) * p->GetStep();
    else { const double n = p->ToNormalized(mStartV) + dy / (mod.S ? 1200.0 : 240.0); v = p->FromNormalized(std::clamp(n, 0.0, 1.0)); }
    SetValueFromUserInput(p->ToNormalized(std::clamp(v, p->GetMin(), p->GetMax())));
  }
  void OnPopupMenuSelection(IPopupMenu* menu, int) override {
    const IParam* p = GetParam();
    if (menu && p && menu->GetChosenItemIdx() >= 0) SetValueFromUserInput(p->ToNormalized(p->GetMin() + menu->GetChosenItemIdx()));
  }
  void OnMouseDblClick(float x, float y, const IMouseMod& mod) override { if (!Menu() && GetParam() && GetParam()->Type() != IParam::kTypeBool) SetValueToDefault(); }
  void OnMouseOver(float x, float y, const IMouseMod& m) override { IControl::OnMouseOver(x, y, m); SetDirty(false); }
  void OnMouseOut() override { IControl::OnMouseOut(); SetDirty(false); }
  bool IsDirty() override { const std::string v = Value(); if (v != mLast) { mLast = v; return true; } return IControl::IsDirty(); }

private:
  bool Menu() const { const IParam* p = GetParam(); return p && p->Type() == IParam::kTypeEnum; }
  std::string Value() const {
    const IParam* p = GetParam();
    if (!p) return "";
    if (mText) return mText(p->Value());
    WDL_String s; p->GetDisplay(s);
    std::string r = s.Get();
    if (p->GetLabel() && *p->GetLabel()) r += p->GetLabel();
    return r;
  }
  std::string mCaption;
  std::function<std::string(double)> mText;
  float mPxPerStep;
  IPopupMenu mMenu;
  float mStartY = 0; double mStartV = 0; bool mDragged = false;
  std::string mLast;
};

}} // namespace meloddity::ui
