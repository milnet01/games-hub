#pragma once

#include <QImage>

#include <functional>

class QPainter;

// Painting a picture in bands of rows, one to a core, at once (GHUB-0261).
// Both runners paint their scene this way, since a frame costs by the pixel.
namespace Bands {

// Runs `paint` once a band over `image`, each on a painter that writes only
// that band's rows and is translated so the whole picture's coordinates
// still hold. `paint` must read only what no band writes, and draw no text.
// Call it only from the GUI thread, never from a task on the global thread
// pool: it waits on that pool, so called from there it could wait on itself.
// (Biomes::split does the same over a pool of its own, so it has no such limit.)
void paint(QImage& image, const std::function<void(QPainter&)>& paint);

} // namespace Bands
