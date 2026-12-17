#pragma once

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantMap>

#include <vector>

// Word suggestions and autocorrect from a word list with frequencies and
// word pairs (data/README.md), plus what the user types, learned on the
// phone only. Nothing here touches the network.
class Predictor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString language READ language NOTIFY languageChanged)
    Q_PROPERTY(bool hasDictionary READ hasDictionary NOTIFY languageChanged)

public:
    explicit Predictor(QObject *parent = nullptr);
    ~Predictor() override;

    QString language() const { return m_language; }
    bool hasDictionary() const { return !m_words.empty(); }

    // Loads the word list for a language such as "en-GB"; languages without
    // one still learn the user's words.
    Q_INVOKABLE void setLanguage(const QString &language);
    // The letter rows of the layout on screen, to know which keys are
    // neighbours (a slip to the next key is the likeliest typo).
    Q_INVOKABLE void setLayoutRows(const QStringList &rows);

    // Suggestions for the word being typed (empty for the next word).
    // Returns { items: [{ text, verbatim }...] best first, autocorrect: the
    // word space would put in place of `typed`, or "" }.
    Q_INVOKABLE QVariantMap suggest(const QString &previous, const QString &typed, bool capitalise) const;
    Q_INVOKABLE bool isKnown(const QString &word) const;

    Q_INVOKABLE void learn(const QString &previous, const QString &word);
    // The user kept a word autocorrect would have changed: never change it again.
    Q_INVOKABLE void accept(const QString &word);
    Q_INVOKABLE void clearLearned();

    // Swipe typing (swipe.cpp). Key centres in design points by letter, as
    // the layout on screen draws them.
    Q_INVOKABLE void setKeyCenters(const QVariantMap &centers);
    // A gesture as flat [x0, y0, x1, y1, ...] in the same points: the words
    // it most likely spells, best first, cased for the sentence.
    Q_INVOKABLE QStringList decodeSwipe(const QVariantList &points, const QString &previous,
                                        bool capitalise) const;
    struct Match {
        QString word;
        float score;
    };
    std::vector<Match> decode(const std::vector<QPointF> &trail, const QString &previous, int count) const;
    // The centres of the Conversation board's English layout (Layouts.js),
    // for tests that run without the QML.
    static QVariantMap boardCenters(const QStringList &rows);
    // How a swiped word is scored: -d^2 / (2 sigma^2) for the mean distance d
    // between the path and the word's own (design points), the same for the
    // two ends against endSigma, plus how common the word is and how well it
    // follows the previous one, scaled. Tuned with tests/swipe-bench.cpp.
    struct SwipeTuning {
        double sigma = 9.0;
        double endSigma = 14.0;
        double frequency = 0.45;
        double pairs = 0.6;
        double lengthSlack = 0.3; // share of the path's length that is no surprise
    };
    SwipeTuning m_swipeTuning;

signals:
    void languageChanged();

private:
    struct Word {
        QString text;
        QString key;
        float weight; // natural log of the count
        bool blocked;
    };
    struct Candidate {
        int index = -1;      // into m_words, or -1 for a learned word
        QString text;
        float score = 0;
        float cost = 0;
        bool completion = false;
    };

    static QString keyOf(const QString &word);
    void load(const QString &base);
    void loadLearned();
    void saveLearned();
    float pairBoost(const QString &previous, const QString &text) const;
    float learnedWeight(const QString &text) const;
    void addCandidate(QHash<QString, Candidate> &out, const Candidate &c) const;
    void corrections(const QString &key, const QString &previous, QHash<QString, Candidate> &out) const;
    void lookup(const QString &variant, float cost, const QString &previous, QHash<QString, Candidate> &out) const;
    QString shape(const QString &word, const QString &typed, bool capitalise) const;

    QString m_language;
    std::vector<Word> m_words;
    QHash<QString, QList<int>> m_byKey;
    std::vector<std::pair<QString, int>> m_sorted; // key, index; for prefixes
    QHash<QString, QList<QPair<int, float>>> m_next; // lower-case previous word, "<s>" at a sentence start
    QSet<QString> m_blocked;
    QHash<QChar, QString> m_neighbours;
    QHash<QChar, QPointF> m_centers;
    QHash<QString, std::vector<int>> m_byEnds; // first and last letter of the key -> words

    QHash<QString, int> m_learned;                  // word -> times typed
    QHash<QString, QString> m_learnedByKey;         // key -> word
    QHash<QString, QHash<QString, int>> m_learnedPairs; // lower-case previous -> word -> times
    QTimer m_saveTimer;
};
