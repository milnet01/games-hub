#pragma once

#include "runner/laneart.h"

namespace CanopyArt {

inline constexpr double kHorizon = 0.445;
inline constexpr QColor kHaze { 0x74, 0x85, 0xd8 };
inline constexpr QColor kMint { 0x65, 0xff, 0xe1 };
inline constexpr QColor kGold { 0xff, 0xd6, 0x32 };
inline constexpr double kTrunkRadius = 0.45;
inline constexpr double kBeamTop = 0.68; // from the top of the tree image

struct Set {
    std::array<LaneArt::Sprite, 3> trees;
    std::array<QImage, 3> litBases;
    LaneArt::Sprite rider;
};

const Set& art(bool night);
QImage sky(QSize size, bool night);
QImage cockpit(QSize size);
void paintRider(QPainter& p);

} // namespace CanopyArt
