// Swipe typing: which words a finger's path across the letters spells.
//
// Every word whose first and last letters lie under the ends of the path is
// a candidate. A candidate must pass near each of its letters in order; the
// survivors are scored on how far the path strays from the word's ideal path
// (the straight lines between its key centres, both resampled to the same
// number of evenly spaced points), plus how common the word is and how well
// it follows the previous word.

#include "predictor.h"

#include <algorithm>
#include <cmath>

namespace {
using Path = std::vector<QPointF>;

constexpr int Samples = 48;
// Design points. Keys are 33 wide and 38 apart, rows 54 apart.
constexpr double EndRadius = 40;   // ends of the path: this close to a key's centre
constexpr double PassRadius = 30;  // every letter: the path comes this close

double distance(const QPointF &a, const QPointF &b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

double length(const Path &p)
{
    double total = 0;
    for (size_t i = 1; i < p.size(); ++i) {
        total += distance(p[i - 1], p[i]);
    }
    return total;
}

// n points evenly spaced along the path.
Path resample(const Path &p, int n)
{
    if (p.size() < 2 || length(p) <= 0) {
        return Path(n, p.empty() ? QPointF() : p.front());
    }
    const double step = length(p) / (n - 1);
    Path out {p.front()};
    out.reserve(n);
    QPointF at = p.front();
    double walked = 0;
    size_t i = 1;
    while (i < p.size() && int(out.size()) < n - 1) {
        const double d = distance(at, p[i]);
        if (walked + d >= step && d > 0) {
            at = at + (p[i] - at) * ((step - walked) / d);
            out.push_back(at);
            walked = 0;
        } else {
            walked += d;
            at = p[i];
            ++i;
        }
    }
    while (int(out.size()) < n) {
        out.push_back(p.back());
    }
    return out;
}
} // namespace

void Predictor::setKeyCenters(const QVariantMap &centers)
{
    m_centers.clear();
    for (auto it = centers.constBegin(); it != centers.constEnd(); ++it) {
        const QVariantList xy = it.value().toList();
        if (it.key().size() == 1 && xy.size() == 2) {
            m_centers.insert(it.key().at(0), QPointF(xy.at(0).toDouble(), xy.at(1).toDouble()));
        }
    }
}

QVariantMap Predictor::boardCenters(const QStringList &rows)
{
    // Layouts.js: 33 point keys 5 apart, rows centred in 382 points from 4;
    // the third row's letters centred between shift and backspace.
    QVariantMap centers;
    const double keysTop = 8 + 38.375 + 10;
    for (int r = 0; r < rows.size() && r < 3; ++r) {
        const int n = rows[r].size();
        double left = 4, right = 386;
        if (r == 2) {
            left = 4.5 + 44 + 5 + 6 + 5;
            right = 390 - left;
        }
        const double w = std::min(33.0, (right - left - (n - 1) * 5) / n);
        const double x0 = left + (right - left - (n * w + (n - 1) * 5)) / 2;
        for (int i = 0; i < n; ++i) {
            centers.insert(QString(rows[r][i]), QVariantList {x0 + i * (w + 5) + w / 2, keysTop + r * 54 + 22});
        }
    }
    return centers;
}

std::vector<Predictor::Match> Predictor::decode(const Path &trail, const QString &previous, int count) const
{
    std::vector<Match> out;
    if (trail.size() < 2 || m_centers.isEmpty()) {
        return out;
    }
    const double trailLength = length(trail);
    const Path sampled = resample(trail, Samples);

    auto near = [this](const QPointF &p) {
        QString keys;
        QChar nearest;
        double best = 1e9;
        for (auto it = m_centers.constBegin(); it != m_centers.constEnd(); ++it) {
            const double d = distance(p, it.value());
            if (d < EndRadius) {
                keys.append(it.key());
            }
            if (d < best) {
                best = d;
                nearest = it.key();
            }
        }
        return keys.isEmpty() ? QString(nearest) : keys;
    };
    const QString firsts = near(trail.front());
    const QString lasts = near(trail.back());

    // The word's own path, or empty when a letter has no key here.
    auto ideal = [this](const QString &key) {
        Path p;
        for (QChar c : key) {
            const auto it = m_centers.constFind(c);
            if (it == m_centers.constEnd()) {
                return Path();
            }
            if (p.empty() || p.back() != *it) {
                p.push_back(*it);
            }
        }
        return p;
    };

    // Each letter in order, near the path: a cheap test that throws out most
    // candidates before the costlier comparison.
    auto passes = [&trail](const Path &letters) {
        size_t j = 0;
        for (const QPointF &c : letters) {
            while (j < trail.size() && distance(trail[j], c) > PassRadius) {
                ++j;
            }
            if (j == trail.size()) {
                return false;
            }
        }
        return true;
    };

    auto score = [&](const Path &letters, float weight, const QString &text) -> double {
        const double l = length(letters);
        if (l > 1.6 * trailLength + 60 || l < 0.45 * trailLength - 60) {
            return -1e9;
        }
        if (!passes(letters)) {
            return -1e9;
        }
        const Path p = resample(letters, Samples);
        double d = 0;
        for (int i = 0; i < Samples; ++i) {
            d += distance(p[i], sampled[i]);
        }
        d /= Samples;
        const double ends = distance(p.front(), sampled.front()) + distance(p.back(), sampled.back());
        const SwipeTuning &k = m_swipeTuning;
        // A path much longer or shorter than the word's went somewhere else.
        const double stretch = (l - trailLength) / (k.lengthSlack * trailLength + 20);
        return -d * d / (2 * k.sigma * k.sigma) - ends * ends / (2 * k.endSigma * k.endSigma)
               - stretch * stretch / 2
               + k.frequency * weight + k.pairs * pairBoost(previous, text) + learnedWeight(text);
    };

    QHash<QString, double> scores;
    for (QChar f : firsts) {
        for (QChar l : lasts) {
            const auto bucket = m_byEnds.constFind(QString(f) + l);
            if (bucket == m_byEnds.constEnd()) {
                continue;
            }
            for (int i : *bucket) {
                const Word &w = m_words[i];
                if (w.blocked) {
                    continue;
                }
                const Path letters = ideal(w.key);
                if (letters.size() < 2) {
                    continue;
                }
                const double s = score(letters, w.weight, w.text);
                if (s > -1e8) {
                    auto it = scores.find(w.text);
                    if (it == scores.end() || *it < s) {
                        scores.insert(w.text, s);
                    }
                }
            }
        }
    }
    // Words the user has taught the keyboard.
    for (auto it = m_learnedByKey.constBegin(); it != m_learnedByKey.constEnd(); ++it) {
        const QString &key = it.key();
        if (key.size() < 2 || !firsts.contains(key.front()) || !lasts.contains(key.back())
            || m_learned.value(it.value()) < 2) {
            continue;
        }
        const Path letters = ideal(key);
        if (letters.size() >= 2) {
            const double s = score(letters, 8.0f, it.value());
            if (s > -1e8 && s > scores.value(it.value(), -1e9)) {
                scores.insert(it.value(), s);
            }
        }
    }

    for (auto it = scores.constBegin(); it != scores.constEnd(); ++it) {
        out.push_back({it.key(), float(it.value())});
    }
    std::sort(out.begin(), out.end(), [](const Match &a, const Match &b) { return a.score > b.score; });
    if (int(out.size()) > count) {
        out.resize(count);
    }
    return out;
}

QStringList Predictor::decodeSwipe(const QVariantList &points, const QString &previous, bool capitalise) const
{
    Path trail;
    trail.reserve(points.size() / 2);
    for (int i = 0; i + 1 < points.size(); i += 2) {
        trail.emplace_back(points.at(i).toDouble(), points.at(i + 1).toDouble());
    }
    QStringList words;
    for (const Match &m : decode(trail, previous.isEmpty() ? QStringLiteral("<s>") : previous.toLower(), 3)) {
        words << shape(m.word, QString(), capitalise);
    }
    return words;
}
