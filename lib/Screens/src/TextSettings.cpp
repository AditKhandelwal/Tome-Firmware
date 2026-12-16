#include "TextSettings.h"

namespace tome {

namespace {
const uint8_t kSizes[TextSettings::kSizeChoices] = {22, 24, 26, 28, 30, 32, 36, 40, 44, 48};
struct Weight {
  const char* name;
  int16_t fontWeight;
  uint8_t cut;
};
// Regular (400, 50%) is what Tome used before there was a choice.
const Weight kWeights[TextSettings::kWeightChoices] = {
    {"Light", 300, 62},
    {"Regular", 400, 50},
    {"Medium", 500, 40},
    {"Bold", 700, 30},
};

const uint8_t kSpacings[TextSettings::kSpacingChoices] = {100, 115, 130, 145, 160};
const uint8_t kMargins[TextSettings::kMarginChoices] = {12, 24, 40};
const char* const kMarginNames[TextSettings::kMarginChoices] = {"Narrow", "Normal", "Wide"};
const char* const kParagraphNames[TextSettings::kParagraphChoices] = {"Indent", "Gap", "Both"};

int clampWeight(int choice) {
  return choice >= 0 && choice < TextSettings::kWeightChoices ? choice : TextSettings::kDefaultWeight;
}
}  // namespace

int TextSettings::sizePx(int choice) {
  if (choice < 0 || choice >= kSizeChoices) choice = kDefaultSize;
  return kSizes[choice];
}

const char* TextSettings::weightName(int choice) { return kWeights[clampWeight(choice)].name; }
int TextSettings::fontWeight() const { return kWeights[clampWeight(weightChoice)].fontWeight; }
int TextSettings::cutPercent() const { return kWeights[clampWeight(weightChoice)].cut; }

int TextSettings::spacingPercent() const {
  return kSpacings[spacingChoice < kSpacingChoices ? spacingChoice : kDefaultSpacing];
}
int TextSettings::marginPx() const { return kMargins[marginChoice < kMarginChoices ? marginChoice : kDefaultMargin]; }
const char* TextSettings::paragraphName(int choice) {
  return kParagraphNames[choice >= 0 && choice < kParagraphChoices ? choice : kIndent];
}
const char* TextSettings::marginName(int choice) {
  return kMarginNames[choice >= 0 && choice < kMarginChoices ? choice : kDefaultMargin];
}

bool sanitize(TextSettings& t) {
  const TextSettings before = t;
  if (t.spacingChoice >= TextSettings::kSpacingChoices) t.spacingChoice = TextSettings::kDefaultSpacing;
  if (t.paragraphChoice >= TextSettings::kParagraphChoices) t.paragraphChoice = TextSettings::kIndent;
  if (t.marginChoice >= TextSettings::kMarginChoices) t.marginChoice = TextSettings::kDefaultMargin;
  if (t.sizeChoice >= TextSettings::kSizeChoices) t.sizeChoice = TextSettings::kDefaultSize;
  if (t.weightChoice >= TextSettings::kWeightChoices) t.weightChoice = TextSettings::kDefaultWeight;
  return t != before;
}

}  // namespace tome
