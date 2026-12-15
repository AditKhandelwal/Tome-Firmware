// PictureKind: the two pictures you can choose (Settings > Pictures), and the
// exact size each one must be.
//
// Plain C++ only.

#pragma once

#include <cstdint>

namespace tome {

enum class PictureKind : uint8_t { Home, Sleep };

// Home: the strip under the clock. Sleep: the whole screen.
constexpr int pictureWidth(PictureKind kind) { return kind == PictureKind::Home ? 432 : 480; }
constexpr int pictureHeight(PictureKind kind) { return kind == PictureKind::Home ? 176 : 800; }
// Bytes in Tome's Bitmap packing (rows padded to whole bytes).
constexpr int pictureBytes(PictureKind kind) { return (pictureWidth(kind) + 7) / 8 * pictureHeight(kind); }

constexpr const char* pictureName(PictureKind kind) { return kind == PictureKind::Home ? "home" : "sleep"; }

}  // namespace tome
