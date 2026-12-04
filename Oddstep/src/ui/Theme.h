// Oddstep - colours and text (silver and red, from the approved mockup "Probability Sequencer – UI Mockup")
// SPDX-License-Identifier: MIT
#pragma once
#include "IControl.h"

namespace oddplug { namespace ui {
using namespace iplug::igraphics;

inline const IColor kBg(255, 228, 231, 234);          // window
inline const IColor kHeadTop(255, 242, 243, 245);     // header gradient
inline const IColor kHeadBot(255, 214, 217, 221);
inline const IColor kLine(255, 169, 174, 181);        // borders
inline const IColor kCard(255, 243, 244, 246);        // inspector, buttons
inline const IColor kCardLine(255, 181, 186, 192);
inline const IColor kRowBg(255, 238, 240, 242);       // track headers
inline const IColor kOut(255, 211, 214, 218);         // steps past a track's length
inline const IColor kInk(255, 23, 25, 28);
inline const IColor kInkSoft(255, 62, 67, 74);
inline const IColor kInkDim(255, 79, 85, 92);
inline const IColor kInkOff(255, 107, 113, 120);      // switched-off text
inline const IColor kWhite(255, 255, 255, 255);
inline const IColor kRed(255, 200, 16, 46);
inline const IColor kRedDark(255, 143, 11, 33);
inline const IColor kRedDeep(255, 169, 13, 39);
inline const IColor kBarValue(255, 62, 67, 74);       // lane bars: value, chance (red), range
inline const IColor kBarRange(255, 138, 144, 153);
inline const IColor kTrackBar(255, 211, 214, 218);    // slider tracks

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

}} // namespace oddplug::ui
