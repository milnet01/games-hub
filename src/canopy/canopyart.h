#pragma once

#include "runner/laneart.h"

namespace CanopyArt {

inline constexpr double kHorizon = 0.40;
inline constexpr QColor kHaze { 0x74, 0x85, 0xd8 };
inline constexpr QColor kMint { 0x65, 0xff, 0xe1 };
inline constexpr QColor kGold { 0xff, 0xd6, 0x32 };
inline constexpr QColor kDanger { 0xff, 0x35, 0x52 };

struct Set {
    LaneArt::Sprite tree, fern, lantern, rider;
    std::array<LaneArt::Sprite, 3> plants;
};

const Set& art();
QImage sky(QSize size);
QImage cockpit(QSize size);
void paintRider(QPainter& p);

} // namespace CanopyArt
