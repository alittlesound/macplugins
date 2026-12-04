// Oddstep - small controls shared by the editor
// SPDX-License-Identifier: MIT
#pragma once
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include "IControl.h"
#include "IGraphicsPopupMenu.h"
#include "Theme.h"

namespace oddplug { namespace ui {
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

// A button. Styles: plain (silver card), red (Drag MIDI), and "on" (red fill) when isOn says so.
// A menu button builds its menu when clicked and calls back with the chosen item.
class Btn : public IControl {
public:
  enum Style { kPlain, kRedBtn, kTab };
  Btn(const IRECT& r, std::function<std::string()> label, std::function<void(IControl*)> action,
      std::function<bool()> isOn = nullptr, Style style = kPlain, float size = 17.f)
  : IControl(r), mLabel(std::move(label)), mAction(std::move(action)), mIsOn(std::move(isOn)), mStyle(style), mSize(size) {}

  Btn* Menu(std::function<void(IPopupMenu&)> build, std::function<void(int)> chosen) { mBuild = std::move(build); mChosen = std::move(chosen); return this; }
  Btn* Dice() { mDice = true; return this; }
  Btn* Enabled(std::function<bool()> f) { mEnabled = std::move(f); return this; }
  Btn* Down(std::function<void(IControl*, const IMouseMod&)> f) { mDown = std::move(f); return this; }

  void Draw(IGraphics& g) override {
    const bool on = mIsOn && mIsOn();
    const bool enabled = !mEnabled || mEnabled();
    IColor fill = kCard, line = kLine, fg = kInk;
    if (mStyle == kRedBtn) { fill = mMouseIsOver ? kRedDeep : kRed; line = kRedDark; fg = kWhite; }
    else if (on) { fill = kRed; line = kRedDark; fg = kWhite; }
    else if (mMouseIsOver && enabled) fill = kWhite;
    if (!enabled) fg = kInkOff;
    if (mStyle == kTab) {
      IRECT r = mRECT;
      if (on) { g.FillRoundRect(fill, r, 8.f, 8.f, 0.f, 0.f); }
      g.DrawText(Fit(g, Txt(g, mSize, fg, kBold), Text().c_str(), r.W() - 12), Text().c_str(), r);
      return;
    }
    g.FillRoundRect(fill, mRECT, 8.f);
    g.DrawRoundRect(line, mRECT.GetPadded(-0.75f), 8.f, nullptr, 1.5f);
    IRECT tr = mRECT;
    const std::string t = Text();
    if (mDice) {
      const float s = std::min(26.f, mRECT.H() - 14.f);
      const IRECT ir = t.empty() ? mRECT.GetCentredInside(s, s) : IRECT(mRECT.L + 12, mRECT.MH() - s / 2, mRECT.L + 12 + s, mRECT.MH() + s / 2);
      DrawDice(g, ir, mStyle == kPlain && !on ? kRed : fg);
      tr.L = ir.R + 2;
    }
    if (mBuild) {   // a menu: small arrow on the right (the font has no arrow glyph)
      const float ax = mRECT.R - 16, ay = mRECT.MH();
      g.FillTriangle(fg, ax - 5, ay - 3, ax + 5, ay - 3, ax, ay + 3);
      tr.R -= 18;
    }
    if (!t.empty()) g.DrawText(Fit(g, Txt(g, mSize, fg, kSemi), t.c_str(), tr.W() - 14), t.c_str(), tr);
  }
  bool IsDirty() override {
    const std::string k = Text() + ((mIsOn && mIsOn()) ? "1" : "0") + ((!mEnabled || mEnabled()) ? "e" : "d");
    if (k != mLast) { mLast = k; return true; }
    return IControl::IsDirty();
  }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    if (mEnabled && !mEnabled()) return;
    if (mDown) { mDown(this, mod); return; }
    if (mBuild) {
      mMenu.Clear();
      mBuild(mMenu);
      GetUI()->CreatePopupMenu(*this, mMenu, mRECT);
      return;
    }
    if (mAction) mAction(this);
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
  std::function<std::string()> mLabel;
  std::function<void(IControl*)> mAction;
  std::function<bool()> mIsOn;
  std::function<bool()> mEnabled;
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

}} // namespace oddplug::ui
