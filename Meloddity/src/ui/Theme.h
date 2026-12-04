// Meloddity - colours and text (forest green and cream, from the approved mockup "Meloddity – UI mockup")
// SPDX-License-Identifier: MIT
#pragma once
#include "IControl.h"

namespace meloddity { namespace ui {
using namespace iplug::igraphics;

inline const IColor kBg(255, 239, 232, 212);          // window
inline const IColor kHead(255, 36, 71, 45);           // header bar
inline const IColor kHeadLine(255, 22, 48, 29);
inline const IColor kHeadBtn(255, 47, 93, 58);        // header buttons
inline const IColor kHeadBtnLine(255, 94, 127, 98);
inline const IColor kPanel(255, 248, 244, 232);       // sections
inline const IColor kPanelLine(255, 201, 190, 158);
inline const IColor kCard(255, 255, 253, 246);        // cards, cells, faders
inline const IColor kOffScale(255, 239, 232, 212);    // faders of notes outside the scale
inline const IColor kTrack(255, 226, 217, 191);       // fader and slider tracks
inline const IColor kWaveBg(255, 243, 237, 220);
inline const IColor kInk(255, 30, 42, 31);
inline const IColor kInkSoft(255, 61, 70, 54);
inline const IColor kInkDim(255, 78, 90, 69);
inline const IColor kInkOff(255, 150, 146, 124);
inline const IColor kCream(255, 244, 238, 220);
inline const IColor kGreen(255, 47, 93, 58);
inline const IColor kGreenDark(255, 30, 58, 37);
inline const IColor kGreenLight(255, 159, 211, 166);
inline const IColor kGreenPale(255, 220, 239, 217);
inline const IColor kTan(255, 138, 127, 94);          // range faders
inline const IColor kLedOn(255, 76, 196, 106);
inline const IColor kLedOff(255, 35, 64, 42);
inline const IColor kKnobLo(255, 220, 211, 184);
inline const IColor kCreamBtn(255, 220, 211, 184);

inline const char* const kRegular = "Regular";
inline const char* const kSemi = "SemiBold";
inline const char* const kBold = "Bold";

// Sizes are CSS pixels (em) of the 1600-wide layout. NanoVG sizes text by line height: 1.521 em for Titillium Web.
constexpr float kEmToNvg = 1.521f;

// Window sizes, as drawing scales of the 1600-wide layout: 75%, 100%, 150%, 200%. "100%" is 1200 points wide.
constexpr float kScales[4] = { 0.5625f, 0.75f, 1.125f, 1.5f };
inline const char* const kScaleNames[4] = { "75%", "100%", "150%", "200%" };
constexpr float kSmallTextBoost = 1.25f;
inline float TextBoost(const IGraphics& g) { return g.GetDrawScale() < 0.6f ? kSmallTextBoost : 1.f; }

inline IText Txt(const IGraphics& g, float size, const IColor& c, const char* font = kSemi, EAlign a = EAlign::Center, EVAlign v = EVAlign::Middle)
{ return IText(size * kEmToNvg * TextBoost(g), c, font, a, v); }

}} // namespace meloddity::ui
