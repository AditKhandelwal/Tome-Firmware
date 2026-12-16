// TextSettings: how the reading text looks (the reading menu's Text panel).
// One look for every book (user's choice, 2026-12-15, like Kindle).
//
// Sizes and weights are fixed lists, stored as positions in them, so - / +
// just move along the list and a stored value can't be something odd.
//
// Plain C++ only.

#pragma once

#include <cstdint>

namespace tome {

struct TextSettings {
  // Font size in pixels: 22, 24, 26, 28, 30, 32, 36, 40, 44, 48.
  static constexpr int kSizeChoices = 10;
  static constexpr uint8_t kDefaultSize = 4;  // 30 px, the size before there was a choice
  uint8_t sizeChoice = kDefaultSize;

  // Light, Regular, Medium, Bold. Each sets the font's own weight (only
  // "variable" fonts have one) AND the cut: how dark FreeType's grey must be
  // to become a black pixel. A lower cut gives thicker strokes, so the
  // weight changes the look of every font, variable or not.
  static constexpr int kWeightChoices = 4;
  static constexpr uint8_t kDefaultWeight = 1;  // Regular
  uint8_t weightChoice = kDefaultWeight;

  // Layout tab. Line spacing in % of the font's line height: 100, 115, 130,
  // 145, 160 (100 = as the font says: the look before there was a choice).
  static constexpr int kSpacingChoices = 5;
  static constexpr uint8_t kDefaultSpacing = 0;
  uint8_t spacingChoice = kDefaultSpacing;
  // Paragraphs (EPUBs; a .txt keeps its own blank lines): an indented first
  // line, a half-line gap between paragraphs (no indent), or both.
  enum Paragraphs : uint8_t { kIndent = 0, kGap = 1, kBoth = 2 };
  static constexpr int kParagraphChoices = 3;
  bool paragraphIndent() const { return paragraphChoice != kGap; }
  bool paragraphGap() const { return paragraphChoice == kGap || paragraphChoice == kBoth; }
  uint8_t paragraphChoice = kIndent;
  // Side margins: Narrow 12, Normal 24 (the old fixed margin), Wide 40 px.
  static constexpr int kMarginChoices = 3;
  static constexpr uint8_t kDefaultMargin = 1;
  uint8_t marginChoice = kDefaultMargin;

  int sizePx() const { return sizePx(sizeChoice); }
  int spacingPercent() const;
  int marginPx() const;
  static const char* paragraphName(int choice);
  static const char* marginName(int choice);
  int fontWeight() const;  // 300-700
  int cutPercent() const;  // 1-99
  const char* weightName() const { return weightName(weightChoice); }

  static int sizePx(int choice);
  static const char* weightName(int choice);

  bool operator==(const TextSettings& o) const {
    return sizeChoice == o.sizeChoice && weightChoice == o.weightChoice && spacingChoice == o.spacingChoice &&
           paragraphChoice == o.paragraphChoice && marginChoice == o.marginChoice;
  }
  bool operator!=(const TextSettings& o) const { return !(*this == o); }
  // Whether the font must be opened again to go from `o` to this (size or
  // weight changed); spacing, paragraphs and margins only need a new layout.
  bool fontDiffers(const TextSettings& o) const { return sizeChoice != o.sizeChoice || weightChoice != o.weightChoice; }
};

// Back to the default for anything out of range; true if anything changed.
bool sanitize(TextSettings& t);

// Opens the reading font as `text` says and returns its glyphs (main.cpp:
// FreeType on the device; a fake in tests). nullptr = it couldn't.
class TextFontLoader {
 public:
  virtual ~TextFontLoader() = default;
  virtual class GlyphCache* loadTextFont(const TextSettings& text) = 0;
  // A change that needs no new font (spacing, paragraphs, margins): only to
  // save it.
  virtual void textChanged(const TextSettings&) {}
  // The Settings panel changed something (footer, refresh, buttons, corner):
  // only to save it.
  virtual void readingChanged() {}
};

}  // namespace tome
