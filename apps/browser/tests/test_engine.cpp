// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

// Checks the parts of Browser that decide what loads: what counts as one
// site, what the address bar treats as an address, the filter channel's
// signature check, and the blocking engine on the lists the bundle ships.

#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QTest>

#include "settings.h"
#include "shield.h"
#include "web.h"

#include <adblock.rs.h>

class TestEngine : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        qputenv("HOME", QDir::tempPath().toUtf8() + "/browser-test-home");
    }

    void siteOf_data()
    {
        QTest::addColumn<QString>("host");
        QTest::addColumn<QString>("site");
        QTest::newRow("plain") << "example.com" << "example.com";
        QTest::newRow("www") << "www.example.com" << "example.com";
        QTest::newRow("deep") << "a.b.news.example.org" << "example.org";
        QTest::newRow("co.uk") << "www.bbc.co.uk" << "bbc.co.uk";
        QTest::newRow("com.au") << "news.abc.com.au" << "abc.com.au";
    }
    void siteOf()
    {
        QFETCH(QString, host);
        QFETCH(QString, site);
        QCOMPARE(Shield::siteOf(host), site);
    }

    void fromInput()
    {
        Web web;
        QCOMPARE(web.fromInput(QStringLiteral("example.com")), QStringLiteral("https://example.com"));
        QCOMPARE(web.fromInput(QStringLiteral("http://example.com/a")), QStringLiteral("http://example.com/a"));
        QVERIFY(web.fromInput(QStringLiteral("how tall is a giraffe")).startsWith(QStringLiteral("https://duckduckgo.com/?q=how%20tall")));
        QVERIFY(web.fromInput(QStringLiteral("giraffe")).startsWith(QStringLiteral("https://duckduckgo.com/?q=giraffe")));
        QCOMPARE(web.fromInput(QStringLiteral("localhost:8080")), QStringLiteral("https://localhost:8080"));
    }

    // RFC 8032 test 1 (empty message).
    void ed25519()
    {
        const QByteArray key = QByteArray::fromHex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
        const QByteArray sig = QByteArray::fromHex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
                                                   "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
        auto slice = [](const QByteArray &b) {
            return rust::Slice<const uint8_t>(reinterpret_cast<const uint8_t *>(b.constData()), size_t(b.size()));
        };
        QVERIFY(verifyEd25519(slice(key), slice(QByteArray()), slice(sig)));
        QVERIFY(!verifyEd25519(slice(key), slice(QByteArray("x")), slice(sig)));
        QByteArray bad = sig;
        bad[0] = char(bad[0] ^ 1);
        QVERIFY(!verifyEd25519(slice(key), slice(QByteArray()), slice(bad)));
    }

    // The shipped EasyList and EasyPrivacy block well known ad and tracker
    // addresses on a news page and leave the page's own files alone.
    void blocksWithShippedLists()
    {
        const QString dir = QStringLiteral(FILTERS_DIR);
        std::vector<rust::String> files{rust::String((dir + QStringLiteral("/easylist.txt")).toStdString()),
                                        rust::String((dir + QStringLiteral("/easyprivacy.txt")).toStdString())};
        auto adb = newAdblock(rust::Slice<const rust::String>(files.data(), files.size()));
        QVERIFY(adb->isValid());
        QVERIFY(adb->ruleCount() > 50000);
        const char *page = "https://www.example-news.com/story";
        QVERIFY(adb->shouldBlock("https://www.google-analytics.com/analytics.js", page, "script", "GET").matched);
        QVERIFY(adb->shouldBlock("https://securepubads.g.doubleclick.net/tag/js/gpt.js", page, "script", "GET").matched);
        QVERIFY(!adb->shouldBlock("https://www.example-news.com/static/app.js", page, "script", "GET").matched);
    }
};

QTEST_GUILESS_MAIN(TestEngine)
#include "test_engine.moc"
