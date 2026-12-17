#pragma once

#include <QImage>
#include <vector>

// What a phone does to a photo after the sensor, for cameras whose only ISP
// is libcamera's software one (it debayers, balances and applies gamma, and
// nothing else). A burst of frames is aligned and merged, which is the only
// thing that takes the grain out of high-gain shots without smearing detail,
// then colour noise is smoothed away, luma lightly denoised and sharpened,
// and the black point and contrast set.
namespace PhotoProcess {

// frames: the same size, Format_RGB32. One frame works too (no merge).
QImage finish(const std::vector<QImage> &frames);

}
