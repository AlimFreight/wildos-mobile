// Swipe typing accuracy, measured off line.
//
//   swipe-bench [--words FILE] [--language en-GB] [--seed N] [--show N]
//
// For each test word it draws a path a finger might take: through every
// letter's key, each aimed off centre by a random amount (a quarter of a key
// on average), joined by a smooth curve and shaken by a point of sensor
// noise. The decoder sees only that path. Prints how often the word comes
// out first (what swipe types) and in the top three (one tap away), for the
// most common words and for less common ones, and the time per decode.
//
// Run with WILD_KEYBOARD_DATA pointing at the word lists (data/).

#include "../src/predictor.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QTextStream>

#include <cmath>
#include <cstdio>
#include <random>

namespace {
using Path = std::vector<QPointF>;

// Catmull-Rom through the points, every couple of design points.
Path smooth(const Path &p)
{
    Path out;
    for (size_t i = 0; i + 1 < p.size(); ++i) {
        const QPointF p0 = i == 0 ? p[i] : p[i - 1];
        const QPointF p1 = p[i], p2 = p[i + 1];
        const QPointF p3 = i + 2 < p.size() ? p[i + 2] : p[i + 1];
        const double len = std::hypot(p2.x() - p1.x(), p2.y() - p1.y());
        const int steps = std::max(2, int(len / 2));
        for (int s = 0; s < steps; ++s) {
            const double t = double(s) / steps, t2 = t * t, t3 = t2 * t;
            out.push_back(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2
                                 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3));
        }
    }
    out.push_back(p.back());
    return out;
}

// The keys a word's path visits: letters without apostrophes or accents,
// a double letter once. Words with the same trace cannot be told apart by
// the path at all ("were" and "we're", "to" and "too").
QString trace(const QString &word)
{
    QString out;
    for (QChar c : word.toLower().normalized(QString::NormalizationForm_D)) {
        if (c.isLetter() && (out.isEmpty() || out.back() != c)) {
            out.append(c);
        }
    }
    return out;
}

struct Result {
    int total = 0, first = 0, three = 0, sameTrace = 0;
    qint64 nanos = 0;
};
} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    auto option = [&](const QString &name, const QString &fallback) {
        const int i = args.indexOf(name);
        return i > 0 && i + 1 < args.size() ? args.at(i + 1) : fallback;
    };
    const QString language = option(QStringLiteral("--language"), QStringLiteral("en-GB"));
    const unsigned seed = option(QStringLiteral("--seed"), QStringLiteral("1")).toUInt();
    const int show = option(QStringLiteral("--show"), QStringLiteral("0")).toInt();
    const QString wordsFile = option(QStringLiteral("--words"), QString());

    qputenv("HOME", "/nonexistent"); // no learned words
    Predictor predictor;
    predictor.setLanguage(language);
    const QStringList rows {QStringLiteral("qwertyuiop"), QStringLiteral("asdfghjkl"), QStringLiteral("zxcvbnm")};
    const QVariantMap centers = Predictor::boardCenters(rows);
    predictor.setKeyCenters(centers);
    Predictor::SwipeTuning &k = predictor.m_swipeTuning;
    k.sigma = option(QStringLiteral("--sigma"), QString::number(k.sigma)).toDouble();
    k.endSigma = option(QStringLiteral("--end-sigma"), QString::number(k.endSigma)).toDouble();
    k.lengthSlack = option(QStringLiteral("--length"), QString::number(k.lengthSlack)).toDouble();
    k.frequency = option(QStringLiteral("--frequency"), QString::number(k.frequency)).toDouble();

    // Test words: a list given, else the word list's own ranks (common: the
    // first 1000 words of two letters or more; less common: every tenth of
    // the next 9000).
    struct Test { QString word; int band; };
    std::vector<Test> tests;
    if (!wordsFile.isEmpty()) {
        QFile f(wordsFile);
        f.open(QIODevice::ReadOnly | QIODevice::Text);
        QTextStream in(&f);
        while (!in.atEnd()) {
            const QString w = in.readLine().trimmed();
            if (!w.isEmpty() && !w.startsWith(QLatin1Char('#'))) {
                tests.push_back({w, 0});
            }
        }
    } else {
        QFile f(qEnvironmentVariable("WILD_KEYBOARD_DATA") + QLatin1Char('/') + language + QStringLiteral(".words"));
        f.open(QIODevice::ReadOnly | QIODevice::Text);
        QTextStream in(&f);
        int rank = 0;
        while (!in.atEnd() && rank < 10000) {
            const QString w = in.readLine().section(QLatin1Char('\t'), 0, 0);
            bool letters = w.size() >= 2;
            for (QChar c : w) {
                letters = letters && (c.isLetter() || c == QLatin1Char('\''));
            }
            if (!letters) {
                continue;
            }
            if (rank < 1000) {
                tests.push_back({w, 0});
            } else if (rank % 10 == 0) {
                tests.push_back({w, 1});
            }
            ++rank;
        }
    }

    std::mt19937 rng(seed);
    // How far off centre a finger aims, in design points (keys are 33 by 44).
    const double aim = option(QStringLiteral("--aim"), QStringLiteral("1")).toDouble();
    std::normal_distribution<double> aimX(0, 7.0 * aim), aimY(0, 8.0 * aim), shake(0, 1.0);
    Result results[2];
    int shown = 0;
    for (const Test &t : tests) {
        Path keys;
        for (QChar c : t.word.toLower()) {
            if (c == QLatin1Char('\'')) {
                continue;
            }
            const QVariantList xy = centers.value(QString(c)).toList();
            if (xy.size() != 2) {
                keys.clear();
                break;
            }
            const QPointF centre(xy[0].toDouble(), xy[1].toDouble());
            if (!keys.empty() && std::hypot(keys.back().x() - centre.x(), keys.back().y() - centre.y()) < 12) {
                continue; // a double letter is one stop
            }
            keys.push_back(centre + QPointF(aimX(rng), aimY(rng)));
        }
        if (keys.size() < 2) {
            continue; // one key: a tap, not a swipe
        }
        Path trail = smooth(keys);
        for (QPointF &p : trail) {
            p += QPointF(shake(rng), shake(rng));
        }
        QElapsedTimer timer;
        timer.start();
        const auto matches = predictor.decode(trail, QStringLiteral("<s>"), 3);
        Result &r = results[t.band];
        r.nanos += timer.nsecsElapsed();
        ++r.total;
        const bool hit1 = !matches.empty() && matches[0].word.compare(t.word, Qt::CaseInsensitive) == 0;
        bool hit3 = false;
        for (const auto &m : matches) {
            hit3 = hit3 || m.word.compare(t.word, Qt::CaseInsensitive) == 0;
        }
        r.first += hit1;
        r.sameTrace += !matches.empty() && trace(matches[0].word) == trace(t.word);
        r.three += hit3;
        if (!hit1 && shown < show) {
            ++shown;
            QStringList got;
            for (const auto &m : matches) {
                got << m.word;
            }
            std::printf("  %-14s -> %s\n", qPrintable(t.word), qPrintable(got.join(QStringLiteral(", "))));
        }
    }
    const char *names[] = {"common (top 1000)", "less common (1000-10000)"};
    for (int b = 0; b < 2; ++b) {
        const Result &r = results[b];
        if (r.total == 0) {
            continue;
        }
        std::printf("%-26s %4d words  first %5.1f%%  top three %5.1f%%  first by trace %5.1f%%  %.2f ms a word\n",
                    names[b], r.total, 100.0 * r.first / r.total, 100.0 * r.three / r.total,
                    100.0 * r.sameTrace / r.total, r.nanos / 1e6 / r.total);
    }
    return 0;
}
