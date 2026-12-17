#include "photoprocess.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <thread>

namespace {

struct Plane {
    int w = 0;
    int h = 0;
    std::vector<float> d;
    Plane() = default;
    Plane(int width, int height, float fill = 0.f) : w(width), h(height), d(size_t(width) * height, fill) {}
    float *row(int y) { return d.data() + size_t(y) * w; }
    const float *row(int y) const { return d.data() + size_t(y) * w; }
};

// Splits [0, n) over the cores.
void parallel(int n, const std::function<void(int, int)> &fn)
{
    const int threads = std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
    if (n < threads * 4) {
        fn(0, n);
        return;
    }
    std::vector<std::thread> pool;
    const int step = (n + threads - 1) / threads;
    for (int t = 0; t < threads; ++t) {
        const int a = t * step;
        const int b = std::min(n, a + step);
        if (a < b) {
            pool.emplace_back(fn, a, b);
        }
    }
    for (std::thread &t : pool) {
        t.join();
    }
}

// Mean over a (2r+1) square, edges clamped. Running sums, so the cost does
// not grow with r; doubles keep the sums exact over a whole row.
Plane box(const Plane &src, int r)
{
    const int w = src.w;
    const int h = src.h;
    Plane tmp(w, h);
    const float norm = 1.f / float(2 * r + 1);
    parallel(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const float *s = src.row(y);
            float *o = tmp.row(y);
            double sum = 0;
            for (int i = -r; i <= r; ++i) {
                sum += s[std::clamp(i, 0, w - 1)];
            }
            for (int x = 0; x < w; ++x) {
                o[x] = float(sum) * norm;
                sum += s[std::min(x + r + 1, w - 1)] - s[std::max(x - r, 0)];
            }
        }
    });
    Plane out(w, h);
    // Down the columns a band of columns at a time, so each thread walks
    // rows in memory order.
    parallel(w, [&](int x0, int x1) {
        const int n = x1 - x0;
        std::vector<double> sum(size_t(n), 0.0);
        for (int i = -r; i <= r; ++i) {
            const float *s = tmp.row(std::clamp(i, 0, h - 1)) + x0;
            for (int x = 0; x < n; ++x) {
                sum[size_t(x)] += s[x];
            }
        }
        for (int y = 0; y < h; ++y) {
            float *o = out.row(y) + x0;
            const float *add = tmp.row(std::min(y + r + 1, h - 1)) + x0;
            const float *sub = tmp.row(std::max(y - r, 0)) + x0;
            for (int x = 0; x < n; ++x) {
                o[x] = float(sum[size_t(x)]) * norm;
                sum[size_t(x)] += add[x] - sub[x];
            }
        }
    });
    return out;
}

Plane combine(const Plane &a, const Plane &b, const std::function<float(float, float)> &fn)
{
    Plane out(a.w, a.h);
    parallel(int(a.d.size() / size_t(a.w)), [&](int y0, int y1) {
        for (size_t i = size_t(y0) * a.w; i < size_t(y1) * a.w; ++i) {
            out.d[i] = fn(a.d[i], b.d[i]);
        }
    });
    return out;
}

// He's guided filter: smooths p where the guide I is flat and keeps p's
// edges where I has them. eps is the guide variance below which an area
// counts as flat.
Plane guided(const Plane &I, const Plane &p, int r, float eps)
{
    const Plane mI = box(I, r);
    const Plane mp = box(p, r);
    const Plane mIp = box(combine(I, p, [](float i, float v) { return i * v; }), r);
    const Plane mII = &I == &p ? mIp : box(combine(I, I, [](float i, float) { return i * i; }), r);
    Plane a(I.w, I.h);
    Plane b(I.w, I.h);
    parallel(I.h, [&](int y0, int y1) {
        for (size_t i = size_t(y0) * I.w; i < size_t(y1) * I.w; ++i) {
            const float var = mII.d[i] - mI.d[i] * mI.d[i];
            const float cov = mIp.d[i] - mI.d[i] * mp.d[i];
            a.d[i] = cov / (var + eps);
            b.d[i] = mp.d[i] - a.d[i] * mI.d[i];
        }
    });
    const Plane ma = box(a, r);
    const Plane mb = box(b, r);
    Plane out(I.w, I.h);
    parallel(I.h, [&](int y0, int y1) {
        for (size_t i = size_t(y0) * I.w; i < size_t(y1) * I.w; ++i) {
            out.d[i] = ma.d[i] * I.d[i] + mb.d[i];
        }
    });
    return out;
}

struct Ycc {
    Plane y, cb, cr;
};

Ycc split(const QImage &img)
{
    const int w = img.width();
    const int h = img.height();
    Ycc out{Plane(w, h), Plane(w, h), Plane(w, h)};
    parallel(h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            const QRgb *s = reinterpret_cast<const QRgb *>(img.constScanLine(y));
            float *py = out.y.row(y);
            float *pb = out.cb.row(y);
            float *pr = out.cr.row(y);
            for (int x = 0; x < w; ++x) {
                const float r = qRed(s[x]) / 255.f;
                const float g = qGreen(s[x]) / 255.f;
                const float b = qBlue(s[x]) / 255.f;
                const float l = 0.299f * r + 0.587f * g + 0.114f * b;
                py[x] = l;
                pb[x] = b - l;
                pr[x] = r - l;
            }
        }
    });
    return out;
}

// Mean absolute difference between a's middle and b shifted by (dx, dy),
// over every step-th pixel.
double sad(const Plane &a, const Plane &b, int dx, int dy, int margin, int step)
{
    double sum = 0;
    long n = 0;
    for (int y = margin; y < a.h - margin; y += step) {
        const float *ra = a.row(y);
        const float *rb = b.row(y + dy);
        for (int x = margin; x < a.w - margin; x += step) {
            sum += std::abs(ra[x] - rb[x + dx]);
            ++n;
        }
    }
    return n ? sum / double(n) : 1e9;
}

struct Shift {
    int dx = 0;
    int dy = 0;
};

// A frame's brightness at a quarter of its size, straight from the image.
Plane smallLuma(const QImage &img)
{
    const int f = 4;
    Plane out(img.width() / f, img.height() / f);
    parallel(out.h, [&](int y0, int y1) {
        for (int y = y0; y < y1; ++y) {
            for (int x = 0; x < out.w; ++x) {
                int s = 0;
                for (int j = 0; j < f; ++j) {
                    const QRgb *r = reinterpret_cast<const QRgb *>(img.constScanLine(y * f + j)) + x * f;
                    for (int i = 0; i < f; ++i) {
                        s += 299 * qRed(r[i]) + 587 * qGreen(r[i]) + 114 * qBlue(r[i]);
                    }
                }
                out.row(y)[x] = float(s) / (1000.f * 255.f * f * f);
            }
        }
    });
    return out;
}

// How far frame moved against ref, in whole pixels: a search on quarter-size
// copies, then a few pixels either way at full size. Hand shake over a
// burst is a shift, not a turn, at these exposure times.
Shift align(const Plane &ref, const Plane &refSmall, const Plane &frame, const Plane &small)
{
    const int range = 12;
    const int margin = range + 2;
    Shift best;
    double bestSad = 1e18;
    for (int dy = -range; dy <= range; ++dy) {
        for (int dx = -range; dx <= range; ++dx) {
            const double s = sad(refSmall, small, dx, dy, margin, 2);
            if (s < bestSad) {
                bestSad = s;
                best = {dx, dy};
            }
        }
    }
    const int fine = 3;
    const int fullMargin = range * 4 + fine + 8;
    Shift out{best.dx * 4, best.dy * 4};
    bestSad = 1e18;
    const Shift start = out;
    for (int dy = -fine; dy <= fine; ++dy) {
        for (int dx = -fine; dx <= fine; ++dx) {
            const double s = sad(ref, frame, start.dx + dx, start.dy + dy, fullMargin, 3);
            if (s < bestSad) {
                bestSad = s;
                out = {start.dx + dx, start.dy + dy};
            }
        }
    }
    return out;
}

// The noise in a plane, from the spread of each pixel against its
// neighbours (median absolute deviation, so edges do not count).
float noiseOf(const Plane &y)
{
    std::vector<float> d;
    d.reserve(size_t(y.w / 4) * (y.h / 4));
    for (int j = 4; j < y.h - 4; j += 4) {
        for (int i = 4; i < y.w - 4; i += 4) {
            const float lap = y.row(j)[i] - 0.25f * (y.row(j - 1)[i] + y.row(j + 1)[i] + y.row(j)[i - 1] + y.row(j)[i + 1]);
            d.push_back(std::abs(lap));
        }
    }
    if (d.empty()) {
        return 0.01f;
    }
    std::nth_element(d.begin(), d.begin() + d.size() / 2, d.end());
    // MAD to sigma, and the Laplacian's own gain (sqrt(1 + 4/16)).
    return d[d.size() / 2] / 0.6745f / 1.118f;
}

// Detail: how much the picture changes pixel to pixel, to pick the sharpest
// frame of the burst as the one the others line up on.
double detailOf(const Plane &small)
{
    double sum = 0;
    for (int y = 1; y < small.h - 1; y += 2) {
        for (int x = 1; x < small.w - 1; x += 2) {
            const float lap = 4 * small.row(y)[x] - small.row(y - 1)[x] - small.row(y + 1)[x]
                - small.row(y)[x - 1] - small.row(y)[x + 1];
            sum += double(lap) * lap;
        }
    }
    return sum;
}

} // namespace

QImage PhotoProcess::finish(const std::vector<QImage> &frames)
{
    if (frames.empty()) {
        return {};
    }
    const int w = frames[0].width();
    const int h = frames[0].height();

    std::vector<QImage> rgb;
    for (const QImage &f : frames) {
        if (f.size() == frames[0].size()) {
            rgb.push_back(f.format() == QImage::Format_RGB32 ? f : f.convertToFormat(QImage::Format_RGB32));
        }
    }

    std::vector<Plane> smalls;
    size_t refIndex = 0;
    double bestDetail = -1;
    for (size_t i = 0; i < rgb.size(); ++i) {
        smalls.push_back(smallLuma(rgb[i]));
        const double d = detailOf(smalls.back());
        if (d > bestDetail) {
            bestDetail = d;
            refIndex = i;
        }
    }
    // One frame in planes at a time besides the reference: a burst of
    // 8 MP frames as floats would take over half a gigabyte.
    const Ycc ref = split(rgb[refIndex]);
    const float sigma = noiseOf(ref.y);

    // Each frame lined up on the reference and added in where it agrees
    // with it. Where something moved, the difference is well above the
    // noise and that frame is left out there, so moving things do not
    // ghost. The difference is averaged over 5x5 first, which takes the
    // noise in it down by five.
    Plane accY = ref.y;
    Plane accB = ref.cb;
    Plane accR = ref.cr;
    Plane weight(w, h, 1.f);
    const float noiseDiff = sigma * 1.4142f / 5.f;
    const float t1 = 2.5f * noiseDiff + 0.004f;
    const float t2 = 6.f * noiseDiff + 0.012f;
    for (size_t i = 0; i < rgb.size(); ++i) {
        if (i == refIndex) {
            continue;
        }
        const Ycc f = split(rgb[i]);
        const Shift s = align(ref.y, smalls[refIndex], f.y, smalls[i]);
        Plane diff(w, h, 1.f);
        parallel(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const int sy = y + s.dy;
                if (sy < 0 || sy >= h) {
                    continue;
                }
                const float *fy = f.y.row(sy);
                const float *ry = ref.y.row(y);
                float *o = diff.row(y);
                for (int x = 0; x < w; ++x) {
                    const int sx = x + s.dx;
                    if (sx >= 0 && sx < w) {
                        o[x] = std::abs(fy[sx] - ry[x]);
                    }
                }
            }
        });
        const Plane d = box(diff, 2);
        parallel(h, [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                const int sy = y + s.dy;
                if (sy < 0 || sy >= h) {
                    continue;
                }
                const float *dr = d.row(y);
                for (int x = 0; x < w; ++x) {
                    const int sx = x + s.dx;
                    if (sx < 0 || sx >= w) {
                        continue;
                    }
                    const float k = std::clamp((t2 - dr[x]) / (t2 - t1), 0.f, 1.f);
                    if (k <= 0.f) {
                        continue;
                    }
                    const size_t at = size_t(y) * w + x;
                    const size_t from = size_t(sy) * w + sx;
                    accY.d[at] += k * f.y.d[from];
                    accB.d[at] += k * f.cb.d[from];
                    accR.d[at] += k * f.cr.d[from];
                    weight.d[at] += k;
                }
            }
        });
    }
    double weightSum = 0;
    for (size_t i = 0; i < weight.d.size(); ++i) {
        const float k = 1.f / weight.d[i];
        accY.d[i] *= k;
        accB.d[i] *= k;
        accR.d[i] *= k;
        weightSum += weight.d[i];
    }
    smalls.clear();
    // What noise is left after the merge.
    const float merged = sigma / float(std::sqrt(std::max(1.0, weightSum / double(weight.d.size()))));

    // Stuck and dead sensor pixels: a pixel brighter or darker than all
    // eight of its neighbours by more than the noise is pulled back into
    // their range. Lifting a dim scene would otherwise show them as dots.
    {
        const float t = 2.5f * merged;
        Plane fixedY = accY;
        parallel(h, [&](int y0, int y1) {
            for (int row = std::max(y0, 1); row < std::min(y1, h - 1); ++row) {
                const float *up = accY.row(row - 1);
                const float *mid = accY.row(row);
                const float *dn = accY.row(row + 1);
                float *o = fixedY.row(row);
                for (int x = 1; x < w - 1; ++x) {
                    const float n[8] = {up[x - 1], up[x], up[x + 1], mid[x - 1], mid[x + 1], dn[x - 1], dn[x], dn[x + 1]};
                    const auto [lo, hi] = std::minmax_element(n, n + 8);
                    if (mid[x] < *lo - t) {
                        o[x] = *lo;
                    } else if (mid[x] > *hi + t) {
                        o[x] = *hi;
                    }
                }
            }
        });
        accY = std::move(fixedY);
    }

    // Colour noise is the blotchy purple and green of a cheap camera; the
    // eye wants colour far less sharp than brightness, so it can be smoothed
    // hard, following the brightness edges so colours do not bleed.
    const Plane cb = guided(accY, accB, 8, 0.002f);
    const Plane cr = guided(accY, accR, 8, 0.002f);
    // Brightness only lightly, so fine texture survives, then sharpened.
    const float lumaEps = std::max(0.00005f, 2.f * merged * merged);
    Plane y = guided(accY, accY, 2, lumaEps);
    const Plane blur = box(y, 2);
    const float amount = 0.55f;
    parallel(h, [&](int y0, int y1) {
        for (size_t i = size_t(y0) * w; i < size_t(y1) * w; ++i) {
            y.d[i] += amount * (y.d[i] - blur.d[i]);
        }
    });

    // Brightness: a dim scene is lifted towards a normal midtone, as a
    // phone's night mode does (the merge is what keeps the lift clean),
    // in linear light with the highlights rolled off so lamps do not
    // burn out. A bright scene is left alone.
    std::vector<int> hist(1024, 0);
    for (float v : y.d) {
        ++hist[size_t(std::clamp(int(v * 1023.f), 0, 1023))];
    }
    const long total = long(y.d.size());
    auto percentile = [&](long below) {
        long run = 0;
        int i = 0;
        while (i < 1023 && run + hist[size_t(i)] < below) {
            run += hist[size_t(i++)];
        }
        return i / 1023.f;
    };
    // Only a little black point: what the sensor calls black is already
    // taken off, and more than this crushes shadows in a dim room.
    const float black = std::min(percentile(total / 200), 0.03f);
    const float median = std::max(percentile(total / 2) - black, 0.01f);
    const float lift = std::clamp(std::pow(0.40f / median, 2.2f), 1.f, 8.f);

    // Any colour cast left on the merged picture. The software ISP balances
    // the whole frame to grey, so a big coloured thing (a brown beam) tints
    // the white wall beside it the opposite way. A phone balances on what
    // is bright and nearly neutral instead: the brightest fifth of the
    // picture, leaving out anything strongly coloured.
    const float bright = percentile(total * 4 / 5);
    double sumB = 0;
    double sumR = 0;
    long counted = 0;
    for (size_t i = 0; i < y.d.size(); i += 5) {
        const float c2 = cb.d[i] * cb.d[i] + cr.d[i] * cr.d[i];
        if (y.d[i] >= bright && y.d[i] < 0.97f && c2 < 0.01f) {
            sumB += cb.d[i];
            sumR += cr.d[i];
            ++counted;
        }
    }
    // Most of the way, not all: a little of the light's own colour keeps a
    // lamp-lit room from looking like daylight.
    const float castB = counted > 1000 ? 0.6f * std::clamp(float(sumB / counted), -0.06f, 0.06f) : 0.f;
    const float castR = counted > 1000 ? 0.6f * std::clamp(float(sumR / counted), -0.06f, 0.06f) : 0.f;

    QImage out(w, h, QImage::Format_RGB32);
    parallel(h, [&](int y0, int y1) {
        for (int row = y0; row < y1; ++row) {
            QRgb *o = reinterpret_cast<QRgb *>(out.scanLine(row));
            const float *py = y.row(row);
            const float *pb = cb.row(row);
            const float *pr = cr.row(row);
            for (int x = 0; x < w; ++x) {
                const float l0 = std::clamp((py[x] - black) / (1.f - black), 0.f, 1.f);
                float l = l0;
                if (lift > 1.01f) {
                    // Reinhard with its white at the lift: the old white
                    // stays white, everything under it comes up.
                    const float lin = std::pow(l0, 2.2f) * lift;
                    l = std::pow(lin * (1.f + lin / (lift * lift)) / (1.f + lin), 1.f / 2.2f);
                }
                // A gentle S curve for the contrast the soft ISP lacks.
                l -= 0.08f * l * (1.f - l) * (1.f - 2.f * l);
                // Colour follows the brightness it sits on.
                const float k = l0 > 0.01f ? std::min(l / l0, 4.f) : 1.f;
                const float r = l + (pr[x] - castR) * k;
                const float b = l + (pb[x] - castB) * k;
                const float g = (l - 0.299f * r - 0.114f * b) / 0.587f;
                o[x] = qRgb(int(std::clamp(r, 0.f, 1.f) * 255.f + 0.5f),
                            int(std::clamp(g, 0.f, 1.f) * 255.f + 0.5f),
                            int(std::clamp(b, 0.f, 1.f) * 255.f + 0.5f));
            }
        }
    });
    return out;
}
