#include "predictor.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextStream>

#include <algorithm>
#include <cmath>

Q_LOGGING_CATEGORY(lcPredict, "wild.keyboard.predict")

namespace {
// Costs are in the same unit as word weights (natural log of a count), so a
// typo fix must make up for its cost in how much more common the word is.
constexpr float CostCaseOrApostrophe = 0.3f;
constexpr float CostNeighbour = 2.2f;
constexpr float CostOtherKey = 4.8f;
constexpr float CostDropped = 3.2f;   // the user typed a letter too many
constexpr float CostMissed = 3.4f;    // the user missed a letter
constexpr float CostSwapped = 3.0f;
constexpr float CompletionPenalty = 1.5f;
constexpr int MaxLearned = 5000;
constexpr int MinUsesToTrust = 2;

QString dataDir()
{
    const QString dev = qEnvironmentVariable("WILD_KEYBOARD_DATA");
    return dev.isEmpty() ? QStringLiteral(WILD_KEYBOARD_DATADIR) : dev;
}

QString learnedPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/wildos/keyboard/learned.tsv");
}

bool hasLetter(const QString &s)
{
    return std::any_of(s.begin(), s.end(), [](QChar c) { return c.isLetter(); });
}
} // namespace

Predictor::Predictor(QObject *parent)
    : QObject(parent)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(5000);
    connect(&m_saveTimer, &QTimer::timeout, this, &Predictor::saveLearned);
    setLayoutRows({QStringLiteral("qwertyuiop"), QStringLiteral("asdfghjkl"), QStringLiteral("zxcvbnm")});
    loadLearned();
}

Predictor::~Predictor()
{
    if (m_saveTimer.isActive()) {
        saveLearned();
    }
}

QString Predictor::keyOf(const QString &word)
{
    const QString decomposed = word.normalized(QString::NormalizationForm_D);
    QString key;
    key.reserve(decomposed.size());
    for (QChar c : decomposed) {
        if (c.isMark() || c == QLatin1Char('\'') || c == QChar(0x2019)) {
            continue;
        }
        key.append(c.toLower());
    }
    return key;
}

void Predictor::setLanguage(const QString &language)
{
    if (language == m_language) {
        return;
    }
    m_language = language;
    m_words.clear();
    m_byKey.clear();
    m_sorted.clear();
    m_next.clear();
    m_blocked.clear();
    m_byEnds.clear();

    QString base = language;
    if (!QFileInfo::exists(dataDir() + QLatin1Char('/') + base + QStringLiteral(".words"))
        && language.startsWith(QLatin1String("en"))) {
        base = QStringLiteral("en-GB");
    }
    load(base);
    emit languageChanged();
}

void Predictor::load(const QString &base)
{
    QFile words(dataDir() + QLatin1Char('/') + base + QStringLiteral(".words"));
    if (!words.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qCInfo(lcPredict) << "no word list for" << m_language << "; learning the user's words only";
        return;
    }
    QFile blocked(dataDir() + QStringLiteral("/blocked.txt"));
    if (blocked.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&blocked);
        while (!in.atEnd()) {
            const QString w = in.readLine().trimmed();
            if (!w.isEmpty() && !w.startsWith(QLatin1Char('#'))) {
                m_blocked.insert(w);
            }
        }
    }

    QHash<QString, int> index;
    QTextStream in(&words);
    m_words.reserve(40000);
    while (!in.atEnd()) {
        const QString line = in.readLine();
        const int tab = line.indexOf(QLatin1Char('\t'));
        if (tab <= 0) {
            continue;
        }
        Word w;
        w.text = line.left(tab);
        w.key = keyOf(w.text);
        w.weight = std::log(std::max(1.0, line.mid(tab + 1).toDouble()));
        w.blocked = m_blocked.contains(w.text.toLower());
        const int i = int(m_words.size());
        index.insert(w.text, i);
        m_byKey[w.key].append(i);
        if (w.key.size() >= 2) {
            m_byEnds[QString(w.key.front()) + w.key.back()].push_back(i);
        }
        m_sorted.emplace_back(w.key, i);
        m_words.push_back(std::move(w));
    }
    std::sort(m_sorted.begin(), m_sorted.end());

    QFile pairs(dataDir() + QLatin1Char('/') + base + QStringLiteral(".pairs"));
    if (pairs.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream pin(&pairs);
        while (!pin.atEnd()) {
            const QStringList f = pin.readLine().split(QLatin1Char('\t'));
            if (f.size() != 3) {
                continue;
            }
            const int i = index.value(f[1], -1);
            if (i >= 0) {
                m_next[f[0]].append({i, float(std::log1p(f[2].toDouble()))});
            }
        }
    }
    qCInfo(lcPredict) << "loaded" << m_words.size() << "words and" << m_next.size() << "word pairs for" << base;
}

void Predictor::setLayoutRows(const QStringList &rows)
{
    // Neighbours: the keys either side, and the two keys touching it in the
    // rows above and below (rows are offset by about half a key).
    m_neighbours.clear();
    for (int r = 0; r < rows.size(); ++r) {
        for (int i = 0; i < rows[r].size(); ++i) {
            QString n;
            auto add = [&](int row, int col) {
                if (row >= 0 && row < rows.size() && col >= 0 && col < rows[row].size()) {
                    n.append(rows[row][col]);
                }
            };
            add(r, i - 1);
            add(r, i + 1);
            for (int dr : {-1, 1}) {
                const int row = r + dr;
                if (row < 0 || row >= rows.size()) {
                    continue;
                }
                // Rows are centred, so a shorter row sits half a key in.
                const double offset = (rows[r].size() - rows[row].size()) / 2.0;
                const double col = i + offset;
                add(row, int(std::floor(col)));
                add(row, int(std::ceil(col)));
                if (std::floor(col) == col) {
                    add(row, int(col) - 1);
                }
            }
            m_neighbours.insert(rows[r][i], n);
        }
    }
}

float Predictor::learnedWeight(const QString &text) const
{
    const int n = m_learned.value(text, 0);
    return n > 0 ? float(std::log1p(n)) * 1.5f : 0.0f;
}

float Predictor::pairBoost(const QString &previous, const QString &text) const
{
    if (previous.isEmpty()) {
        return 0;
    }
    float boost = 0;
    const auto it = m_next.constFind(previous);
    if (it != m_next.constEnd()) {
        for (const auto &[i, w] : *it) {
            if (m_words[i].text == text) {
                boost += w * 0.5f;
                break;
            }
        }
    }
    const auto lp = m_learnedPairs.constFind(previous);
    if (lp != m_learnedPairs.constEnd()) {
        boost += float(std::log1p(lp->value(text, 0))) * 1.2f;
    }
    return boost;
}

void Predictor::addCandidate(QHash<QString, Candidate> &out, const Candidate &c) const
{
    auto it = out.find(c.text);
    if (it == out.end()) {
        out.insert(c.text, c);
    } else if (c.score > it->score) {
        *it = c;
    }
}

void Predictor::lookup(const QString &variant, float cost, const QString &previous,
                       QHash<QString, Candidate> &out) const
{
    const auto it = m_byKey.constFind(variant);
    if (it != m_byKey.constEnd()) {
        for (int i : *it) {
            const Word &w = m_words[i];
            if (w.blocked) {
                continue;
            }
            Candidate c;
            c.index = i;
            c.text = w.text;
            c.cost = cost;
            c.score = w.weight + learnedWeight(w.text) + pairBoost(previous, w.text) - cost;
            addCandidate(out, c);
        }
    }
    const QString learned = m_learnedByKey.value(variant);
    if (!learned.isEmpty() && m_learned.value(learned) >= MinUsesToTrust) {
        Candidate c;
        c.text = learned;
        c.cost = cost;
        c.score = 8.0f + learnedWeight(learned) + pairBoost(previous, learned) - cost;
        addCandidate(out, c);
    }
}

void Predictor::corrections(const QString &key, const QString &previous, QHash<QString, Candidate> &out) const
{
    QString alphabet;
    for (auto it = m_neighbours.constBegin(); it != m_neighbours.constEnd(); ++it) {
        alphabet.append(it.key());
    }
    const int n = key.size();

    struct Variant { QString text; float cost; };
    std::vector<Variant> near; // one-edit variants a second edit may start from
    auto first = [&](const QString &v, float cost, bool keep) {
        lookup(v, cost, previous, out);
        if (keep) {
            near.push_back({v, cost});
        }
    };
    for (int i = 0; i < n; ++i) {
        first(key.left(i) + key.mid(i + 1), CostDropped, true);
    }
    for (int i = 0; i + 1 < n; ++i) {
        QString v = key;
        std::swap(v[i], v[i + 1]);
        first(v, CostSwapped, true);
    }
    for (int i = 0; i < n; ++i) {
        const QString neighbours = m_neighbours.value(key[i]);
        for (QChar c : alphabet) {
            if (c == key[i]) {
                continue;
            }
            QString v = key;
            v[i] = c;
            const bool neighbour = neighbours.contains(c);
            first(v, neighbour ? CostNeighbour : CostOtherKey, neighbour);
        }
    }
    for (int i = 0; i <= n; ++i) {
        for (QChar c : alphabet) {
            first(key.left(i) + c + key.mid(i), CostMissed, false);
        }
    }

    float best = 100;
    for (const Candidate &c : std::as_const(out)) {
        if (!c.completion) {
            best = std::min(best, c.cost);
        }
    }
    if (n < 5 || best <= 3.5f) {
        return;
    }
    // Two slips in a longer word: a missed or extra letter, a swap, or a
    // neighbouring key, on top of one of the above.
    for (const Variant &v : near) {
        const int m = v.text.size();
        for (int i = 0; i < m; ++i) {
            lookup(v.text.left(i) + v.text.mid(i + 1), v.cost + CostDropped + 0.5f, previous, out);
            const QString neighbours = m_neighbours.value(v.text[i]);
            for (QChar c : neighbours) {
                QString s = v.text;
                s[i] = c;
                lookup(s, v.cost + CostNeighbour + 0.5f, previous, out);
            }
        }
        for (int i = 0; i + 1 < m; ++i) {
            QString s = v.text;
            std::swap(s[i], s[i + 1]);
            lookup(s, v.cost + CostSwapped + 0.5f, previous, out);
        }
        for (int i = 0; i <= m; ++i) {
            for (QChar c : alphabet) {
                lookup(v.text.left(i) + c + v.text.mid(i), v.cost + CostMissed + 0.5f, previous, out);
            }
        }
    }
}

QString Predictor::shape(const QString &word, const QString &typed, bool capitalise) const
{
    if (typed.size() > 1 && hasLetter(typed) && typed == typed.toUpper()) {
        return word.toUpper();
    }
    if ((!typed.isEmpty() && typed[0].isUpper()) || (typed.isEmpty() && capitalise)) {
        return word.left(1).toUpper() + word.mid(1);
    }
    return word;
}

bool Predictor::isKnown(const QString &word) const
{
    const QString key = keyOf(word);
    const QString lower = word.toLower();
    // Case counts one way: "Hello" is "hello" at the start of a sentence, but
    // "london" or "i" are not "London" or "I".
    const bool capitalTyped = !word.isEmpty() && word.at(0).isUpper();
    for (int i : m_byKey.value(key)) {
        const QString &text = m_words[i].text;
        if (text.toLower() == lower && (text == word || text == lower || capitalTyped)) {
            return true;
        }
    }
    const QString learned = m_learnedByKey.value(key);
    return !learned.isEmpty() && learned.toLower() == lower && m_learned.value(learned) >= MinUsesToTrust;
}

QVariantMap Predictor::suggest(const QString &previous, const QString &typed, bool capitalise) const
{
    QVariantList items;
    QString autocorrect;
    auto item = [](const QString &text, bool verbatim) {
        return QVariantMap {{QStringLiteral("text"), text}, {QStringLiteral("verbatim"), verbatim}};
    };
    const QString prev = previous.isEmpty() ? QStringLiteral("<s>") : previous.toLower();

    if (typed.isEmpty()) {
        QHash<QString, float> scores;
        for (const auto &[i, w] : m_next.value(prev)) {
            if (!m_words[i].blocked) {
                scores[m_words[i].text] = w + learnedWeight(m_words[i].text);
            }
        }
        const auto lp = m_learnedPairs.constFind(prev);
        if (lp != m_learnedPairs.constEnd()) {
            for (auto it = lp->constBegin(); it != lp->constEnd(); ++it) {
                scores[it.key()] += 3.0f + float(std::log1p(it.value())) * 1.5f;
            }
        }
        QList<QPair<float, QString>> ranked;
        for (auto it = scores.constBegin(); it != scores.constEnd(); ++it) {
            ranked.append({it.value(), it.key()});
        }
        std::sort(ranked.begin(), ranked.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
        for (int i = 0; i < ranked.size() && items.size() < 3; ++i) {
            items.append(item(shape(ranked[i].second, QString(), capitalise), false));
        }
        return {{QStringLiteral("items"), items}, {QStringLiteral("autocorrect"), QString()}};
    }

    const QString key = keyOf(typed);
    if (key.isEmpty()) {
        return {{QStringLiteral("items"), items}, {QStringLiteral("autocorrect"), QString()}};
    }
    const bool known = isKnown(typed);
    const QString lowerTyped = typed.toLower();

    QHash<QString, Candidate> found;
    // The same letters with an apostrophe, accent or capital: "im" is "I'm".
    lookup(key, CostCaseOrApostrophe, prev, found);

    // Words that start with what is typed so far.
    auto from = std::lower_bound(m_sorted.begin(), m_sorted.end(), std::make_pair(key, -1));
    int scanned = 0;
    for (auto it = from; it != m_sorted.end() && it->first.startsWith(key) && scanned < 6000; ++it, ++scanned) {
        const Word &w = m_words[it->second];
        if (w.blocked || it->first.size() == key.size()) {
            continue;
        }
        Candidate c;
        c.index = it->second;
        c.text = w.text;
        c.completion = true;
        c.score = w.weight + learnedWeight(w.text) + pairBoost(prev, w.text) - CompletionPenalty
                  - 0.1f * float(it->first.size() - key.size());
        addCandidate(found, c);
    }
    for (auto it = m_learnedByKey.constBegin(); it != m_learnedByKey.constEnd(); ++it) {
        if (it.key().size() > key.size() && it.key().startsWith(key)
            && m_learned.value(it.value()) >= MinUsesToTrust) {
            Candidate c;
            c.text = it.value();
            c.completion = true;
            c.score = 8.0f + learnedWeight(c.text) + pairBoost(prev, c.text) - CompletionPenalty;
            addCandidate(found, c);
        }
    }

    const bool mixedCase = std::any_of(typed.begin() + 1, typed.end(), [](QChar c) { return c.isUpper(); })
                           && typed != typed.toUpper();
    const bool hasDigit = std::any_of(typed.begin(), typed.end(), [](QChar c) { return c.isDigit(); });
    const bool tryCorrect = !known && !mixedCase && !hasDigit && key.size() >= 2 && key.size() <= 24;
    if (tryCorrect) {
        corrections(key, prev, found);
    }

    QList<Candidate> ranked = found.values();
    std::sort(ranked.begin(), ranked.end(), [](const Candidate &a, const Candidate &b) { return a.score > b.score; });

    auto add = [&](const QString &text, bool verbatim) {
        for (const QVariant &v : std::as_const(items)) {
            if (v.toMap().value(QStringLiteral("text")).toString().compare(text, Qt::CaseInsensitive) == 0) {
                return;
            }
        }
        if (items.size() < 3) {
            items.append(item(text, verbatim));
        }
    };

    if (known) {
        add(typed, false);
    } else {
        // How far a fix may go grows with the word: two letters allow only
        // a capital or apostrophe ("i", "im"), longer words a real typo.
        const float limit = key.size() <= 2 ? 1.0f : key.size() <= 4 ? 3.6f : key.size() <= 7 ? 6.5f : 7.6f;
        for (const Candidate &c : std::as_const(ranked)) {
            const bool sameWord = c.text == typed || (typed.at(0).isUpper() && c.text.toLower() == lowerTyped);
            if (!c.completion && c.cost <= limit && !sameWord) {
                autocorrect = shape(c.text, typed, capitalise);
                break;
            }
        }
        if (!autocorrect.isEmpty()) {
            add(autocorrect, false);
        }
        add(typed, true);
    }
    for (const Candidate &c : std::as_const(ranked)) {
        add(shape(c.text, typed, capitalise), false);
    }
    return {{QStringLiteral("items"), items}, {QStringLiteral("autocorrect"), autocorrect}};
}

void Predictor::learn(const QString &previous, const QString &word)
{
    if (word.isEmpty() || word.size() > 40 || !hasLetter(word)) {
        return;
    }
    // A capital that only marks the start of a sentence is not part of the word.
    QString form = word;
    const QString key = keyOf(word);
    for (int i : m_byKey.value(key)) {
        if (m_words[i].text.compare(word, Qt::CaseInsensitive) == 0) {
            form = m_words[i].text;
            break;
        }
    }
    m_learned[form] += 1;
    m_learnedByKey.insert(keyOf(form), form);
    m_learnedPairs[previous.isEmpty() ? QStringLiteral("<s>") : previous.toLower()][form] += 1;

    if (m_learned.size() > MaxLearned) {
        // Forget the words used least.
        QList<QPair<int, QString>> counts;
        for (auto it = m_learned.constBegin(); it != m_learned.constEnd(); ++it) {
            counts.append({it.value(), it.key()});
        }
        std::sort(counts.begin(), counts.end());
        for (int i = 0; i < counts.size() / 5; ++i) {
            m_learned.remove(counts[i].second);
            m_learnedByKey.remove(keyOf(counts[i].second));
        }
    }
    m_saveTimer.start();
}

void Predictor::accept(const QString &word)
{
    if (word.isEmpty() || !hasLetter(word)) {
        return;
    }
    m_learned[word] = std::max(m_learned.value(word), MinUsesToTrust);
    m_learnedByKey.insert(keyOf(word), word);
    m_saveTimer.start();
}

void Predictor::clearLearned()
{
    m_learned.clear();
    m_learnedByKey.clear();
    m_learnedPairs.clear();
    m_saveTimer.stop();
    QFile::remove(learnedPath());
    qCInfo(lcPredict) << "learned words cleared";
}

void Predictor::loadLearned()
{
    QFile f(learnedPath());
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    QTextStream in(&f);
    while (!in.atEnd()) {
        const QStringList p = in.readLine().split(QLatin1Char('\t'));
        if (p.size() == 3 && p[0] == QLatin1String("w")) {
            m_learned.insert(p[1], p[2].toInt());
            m_learnedByKey.insert(keyOf(p[1]), p[1]);
        } else if (p.size() == 4 && p[0] == QLatin1String("p")) {
            m_learnedPairs[p[1]].insert(p[2], p[3].toInt());
        }
    }
}

void Predictor::saveLearned()
{
    const QString path = learnedPath();
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        qCWarning(lcPredict) << "cannot save learned words:" << f.errorString();
        return;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QTextStream out(&f);
    for (auto it = m_learned.constBegin(); it != m_learned.constEnd(); ++it) {
        out << "w\t" << it.key() << '\t' << it.value() << '\n';
    }
    for (auto it = m_learnedPairs.constBegin(); it != m_learnedPairs.constEnd(); ++it) {
        for (auto jt = it->constBegin(); jt != it->constEnd(); ++jt) {
            if (m_learned.contains(jt.key())) {
                out << "p\t" << it.key() << '\t' << jt.key() << '\t' << jt.value() << '\n';
            }
        }
    }
    out.flush();
    f.commit();
}
