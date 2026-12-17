#include "db.h"
#include "ical.h"
#include "numbers.h"
#include "vcard.h"
#include "xml.h"

#include <QDateTime>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

namespace
{
QString readData(const char *name)
{
    QFile f(QStringLiteral(TEST_DATA "/") + QLatin1String(name));
    f.open(QIODevice::ReadOnly);
    return QString::fromUtf8(f.readAll());
}

qint64 utc(int y, int m, int d, int h, int min)
{
    return QDateTime(QDate(y, m, d), QTime(h, min), QTimeZone::UTC).toMSecsSinceEpoch();
}
}

class PimTest : public QObject
{
    Q_OBJECT
private slots:
    void numberKeys()
    {
        QCOMPARE(numbers::key("+44 7700 900456"), numbers::key("07700 900456"));
        QCOMPARE(numbers::key("0044-7700-900456"), numbers::key("(07700) 900-456"));
        QVERIFY(numbers::key("07700 900456") != numbers::key("07700 900457"));
        QCOMPARE(numbers::key("112"), QStringLiteral("112"));
        QCOMPARE(numbers::digits("+44 (0) 20"), QStringLiteral("+44020"));
    }

    void parseCards()
    {
        const QStringList cards = vcard::split(readData("contacts.vcf"));
        QCOMPARE(cards.size(), 3);

        const QVariantMap ana = vcard::parse(cards.at(0));
        QCOMPARE(ana.value("name").toString(), QStringLiteral("Ana Okafor"));
        QCOMPARE(ana.value("given").toString(), QStringLiteral("Ana"));
        QCOMPARE(ana.value("org").toString(), QStringLiteral("Riverside Clinic"));
        QCOMPARE(ana.value("birthday").toString(), QStringLiteral("--03-14"));
        QCOMPARE(ana.value("note").toString(), QStringLiteral("Met at the, conference\nBring the book"));
        QVERIFY(ana.value("starred").toBool());
        QCOMPARE(ana.value("groups").toStringList(), QStringList{"Family"});
        const QVariantList nums = ana.value("numbers").toList();
        QCOMPARE(nums.size(), 2);
        QCOMPARE(nums.at(0).toMap().value("label").toString(), QStringLiteral("mobile"));
        QCOMPARE(nums.at(1).toMap().value("label").toString(), QStringLiteral("work"));
        QCOMPARE(ana.value("addresses").toList().first().toMap().value("value").toString(),
                 QStringLiteral("12 Mill Lane, Leeds, LS1 4AB, United Kingdom"));

        const QVariantMap jorg = vcard::parse(cards.at(1));
        QCOMPARE(jorg.value("name").toString(), QString::fromUtf8("Jörg Müller"));

        QByteArray photo;
        const QVariantMap sam = vcard::parse(cards.at(2), &photo);
        QVERIFY(photo.startsWith("\x89PNG"));
        QVERIFY(sam.value("starred").toBool());
        QCOMPARE(sam.value("numbers").toList().first().toMap().value("value").toString(), QStringLiteral("+447700900789"));
    }

    void writeKeepsUnknown()
    {
        const QString card = vcard::split(readData("contacts.vcf")).first();
        QVariantMap ana = vcard::parse(card);
        ana["given"] = QStringLiteral("Anna");
        ana.remove("name");
        const QString out = vcard::write(ana, {}, card);
        QVERIFY(out.contains("X-SOCIALPROFILE;type=mastodon:https://example.social/@ana"));
        QVERIFY(out.contains("FN:Anna Okafor"));
        QVERIFY(!out.contains("_$!<Mobile>!$_"));
        const QVariantMap back = vcard::parse(out);
        QCOMPARE(back.value("numbers").toList().size(), 2);
        QCOMPARE(back.value("note").toString(), ana.value("note").toString());
        QVERIFY(back.value("starred").toBool());
        for (const QString &line : out.split("\r\n")) {
            QVERIFY(line.toUtf8().size() <= 75);
        }
    }

    void expandSeries()
    {
        QString method;
        const QList<ical::Object> objs = ical::split(readData("invite.ics"), &method);
        QCOMPARE(method, QStringLiteral("REQUEST"));
        QCOMPARE(objs.size(), 2);
        const QString standup = objs.at(0).text;
        const auto occ = ical::expand(standup, utc(2026, 11, 1, 0, 0), utc(2026, 11, 24, 0, 0));
        // 2 Nov, (9 Nov excluded), 16 Nov moved to 10:00, 23 Nov.
        QCOMPARE(occ.size(), 3);
        QCOMPARE(occ.at(0).start, utc(2026, 11, 2, 14, 0));
        QCOMPARE(occ.at(0).end, utc(2026, 11, 2, 14, 30));
        QCOMPARE(occ.at(0).alarms, QList<qint64>{utc(2026, 11, 2, 13, 50)});
        QCOMPARE(occ.at(1).start, utc(2026, 11, 16, 15, 0));
        QCOMPARE(occ.at(1).original, utc(2026, 11, 16, 14, 0));
        QCOMPARE(occ.at(1).title, QStringLiteral("Stand-up (moved)"));
        QCOMPARE(occ.at(2).start, utc(2026, 11, 23, 14, 0));

        const QVariantMap e = ical::read(standup);
        QCOMPARE(e.value("timeZone").toString(), QStringLiteral("America/New_York"));
        QCOMPARE(e.value("repeat").toString(), QStringLiteral("weekly"));
        QCOMPARE(e.value("reminders").toList(), QVariantList{10});
        QCOMPARE(e.value("organizer").toMap().value("name").toString(), QStringLiteral("Jo Park"));
        QCOMPARE(e.value("attendees").toList().size(), 2);

        // Leaving one more out.
        const QString fewer = ical::exclude(standup, utc(2026, 11, 23, 14, 0));
        QCOMPARE(ical::expand(fewer, utc(2026, 11, 1, 0, 0), utc(2026, 11, 24, 0, 0)).size(), 2);

        const auto holiday = ical::expand(objs.at(1).text, utc(2026, 12, 1, 0, 0), utc(2027, 1, 1, 0, 0));
        QCOMPARE(holiday.size(), 1);
        QVERIFY(holiday.first().allDay);
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(holiday.first().start).date(), QDate(2026, 12, 25));
        QCOMPARE(QDateTime::fromMSecsSinceEpoch(holiday.first().end).date(), QDate(2026, 12, 27));
    }

    void writeEvent()
    {
        const qint64 start = utc(2026, 11, 23, 9, 0);
        QString text = ical::write({}, {{"title", "Dentist"}, {"start", start}, {"end", start + 3600000},
                                        {"timeZone", "Europe/London"}, {"reminders", QVariantList{15, 60}},
                                        {"rrule", "FREQ=MONTHLY"}, {"location", "High St"}});
        QVariantMap e = ical::read(text);
        QCOMPARE(e.value("title").toString(), QStringLiteral("Dentist"));
        QCOMPARE(e.value("start").toLongLong(), start);
        QCOMPARE(e.value("timeZone").toString(), QStringLiteral("Europe/London"));
        QCOMPARE(e.value("repeat").toString(), QStringLiteral("monthly"));
        QCOMPARE(e.value("reminders").toList().size(), 2);
        QVERIFY(text.contains("BEGIN:VTIMEZONE"));
        // Three months of it.
        QCOMPARE(ical::expand(text, start, start + 70LL * 24 * 3600000).size(), 3);
        text = ical::write(text, {{"title", "Dentist (moved)"}, {"rrule", ""}});
        e = ical::read(text);
        QCOMPARE(e.value("title").toString(), QStringLiteral("Dentist (moved)"));
        QCOMPARE(e.value("location").toString(), QStringLiteral("High St"));
        QCOMPARE(e.value("repeat").toString(), QStringLiteral("none"));
        QVERIFY(text.contains("SEQUENCE:1"));

        // All day, in the phone's own zone.
        const qint64 day = QDateTime(QDate(2026, 12, 31), QTime(0, 0)).toMSecsSinceEpoch();
        const QString nye = ical::write({}, {{"title", "Party"}, {"start", day}, {"allDay", true}});
        QVERIFY(nye.contains("DTSTART;VALUE=DATE:20261231"));
        QVERIFY(nye.contains("DTEND;VALUE=DATE:20270101"));
    }

    void store()
    {
        QTemporaryDir dir;
        QVERIFY(Db::open(dir.path()));
        const QStringList ids = Db::importVCards(readData("contacts.vcf"));
        QCOMPARE(ids.size(), 3);
        // The same file again updates rather than doubles.
        Db::importVCards(readData("contacts.vcf"));
        QCOMPARE(Db::contacts({}).size(), 3);
        QCOMPARE(Db::lookupNumber("07700 900123").value("name").toString(), QStringLiteral("Ana Okafor"));
        QCOMPARE(Db::lookupNumber("+44 20 7946 0018").value("label").toString(), QStringLiteral("work"));
        QVERIFY(Db::lookupNumber("01632 960000").isEmpty());
        QCOMPARE(Db::starredKeys().size(), 3); // Ana's two numbers and Sam's one
        QCOMPARE(Db::contacts({{"search", "riverside"}}).size(), 1);
        QCOMPARE(Db::contacts({{"search", "900456"}}).size(), 1);
        QCOMPARE(Db::contacts({}).first().toMap().value("name").toString(), QStringLiteral("Ana Okafor"));
        QCOMPARE(Db::favourites(0).size(), 2);
        Db::setStarred("ana-1", false);
        QCOMPARE(Db::starredKeys().size(), 1);
        QVERIFY(!Db::photo("sam-2").isEmpty());

        const QString id = Db::saveContact({{"given", "Jo"}, {"family", "Park"},
                                            {"numbers", QVariantList{QVariantMap{{"label", "mobile"}, {"value", "07700 900999"}}}}});
        QCOMPARE(Db::contact(id).value("name").toString(), QStringLiteral("Jo Park"));
        QVERIFY(Db::exportVCards({id}).contains("TEL;TYPE=CELL:07700 900999"));
        Db::deleteContacts({id});
        QVERIFY(Db::lookupNumber("07700 900999").isEmpty());

        Db::saveOwnCard({{"given", "Sam"}, {"numbers", QVariantList{QVariantMap{{"label", "mobile"}, {"value", "07700 900111"}}}}});
        QCOMPARE(Db::ownCard().value("name").toString(), QStringLiteral("Sam"));
        QCOMPARE(Db::contacts({}).size(), 3);

        const QStringList evs = Db::importICalendar(readData("invite.ics"), {});
        QCOMPARE(evs.size(), 2);
        QCOMPARE(Db::occurrences(utc(2026, 11, 1, 0, 0), utc(2026, 11, 24, 0, 0)).size(), 3);
        const QVariantList due = Db::dueReminders(utc(2026, 11, 2, 13, 0), utc(2026, 11, 2, 14, 0));
        QCOMPARE(due.size(), 1);
        QVERIFY(Db::markFired(due.first().toMap().value("key").toString()));
        QVERIFY(!Db::markFired(due.first().toMap().value("key").toString()));
        QCOMPARE(Db::nextEvent(utc(2026, 11, 20, 0, 0), 7LL * 24 * 3600000).value("start").toLongLong(), utc(2026, 11, 23, 14, 0));
        Db::deleteEvent("standup-1", utc(2026, 11, 23, 14, 0));
        QCOMPARE(Db::occurrences(utc(2026, 11, 1, 0, 0), utc(2026, 11, 24, 0, 0)).size(), 2);
    }

    void multistatus()
    {
        const QByteArray xml =
            "<?xml version=\"1.0\"?><d:multistatus xmlns:d=\"DAV:\" xmlns:cal=\"urn:ietf:params:xml:ns:caldav\">"
            "<d:response><d:href>/dav/cal/work/</d:href><d:propstat><d:prop><d:displayname>Work</d:displayname>"
            "<d:resourcetype><d:collection/><cal:calendar/></d:resourcetype>"
            "<cal:supported-calendar-component-set><cal:comp name=\"VEVENT\"/></cal:supported-calendar-component-set>"
            "</d:prop><d:status>HTTP/1.1 200 OK</d:status></d:propstat>"
            "<d:propstat><d:prop><d:getctag/></d:prop><d:status>HTTP/1.1 404 Not Found</d:status></d:propstat></d:response>"
            "<d:response><d:href>/dav/principals/dan/</d:href><d:propstat><d:prop><d:current-user-principal>"
            "<d:href>/dav/principals/dan%20x/</d:href></d:current-user-principal></d:prop>"
            "<d:status>HTTP/1.1 200 OK</d:status></d:propstat></d:response></d:multistatus>";
        const auto r = dav::parseMultistatus(xml);
        QCOMPARE(r.size(), 2);
        QCOMPARE(r.at(0).props.value("displayname"), QStringLiteral("Work"));
        QVERIFY(r.at(0).types.contains("calendar"));
        QCOMPARE(r.at(0).components, QStringList{"VEVENT"});
        QCOMPARE(r.at(0).missing, QStringList{"getctag"});
        QCOMPARE(r.at(1).hrefs.value("current-user-principal").value(0), QStringLiteral("/dav/principals/dan x/"));
    }
};

QTEST_GUILESS_MAIN(PimTest)
#include "pim_test.moc"
