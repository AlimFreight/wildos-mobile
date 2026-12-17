// SPDX-License-Identifier: GPL-3.0-or-later
// The provider parsing against Riseup's real eip-service.json (fetched
// 2026-11-21), and reading configuration files as providers write them.
#include "configs.h"
#include "leap.h"

#include <QFile>
#include <QTest>

class EngineTest : public QObject
{
    Q_OBJECT

private slots:
    void riseupService()
    {
        QFile f(TEST_DATA "/eip-service.json");
        QVERIFY(f.open(QIODevice::ReadOnly));
        const auto s = leap::parseService(f.readAll(), nullptr);
        QVERIFY(s);
        QCOMPARE(s->gateways.size(), 16);
        QVERIFY(s->locations.size() >= 4);
        QCOMPARE(s->openvpn.value("cipher").toString(), QStringLiteral("AES-256-GCM"));
        for (const leap::Gateway &g : s->gateways) {
            QVERIFY(!g.ports.isEmpty());
            QVERIFY(!g.ip.isEmpty());
        }
        // From London (+0, +1 in summer): Paris and Amsterdam (+2 in the file)
        // come before Montreal and Miami (-4).
        const auto near = leap::byTimezone(s->gateways, s->locations, 1);
        QVERIFY(near.first().location == u"Paris" || near.first().location == u"Amsterdam");
        QVERIFY(near.last().location == u"Montreal" || near.last().location == u"Miami");

        const QString conf = leap::openvpnConfig(*s, near.mid(0, 2), "CA", "CERT", "KEY");
        QVERIFY(conf.contains("remote " + near.first().ip + " 80 udp") || conf.contains("remote " + near.first().ip + " 1194 udp"));
        QVERIFY(!conf.contains(" 53 "));
        QVERIFY(conf.contains("cipher AES-256-GCM"));
        QVERIFY(conf.contains("remote-cert-tls server"));
        QVERIFY(conf.contains("<key>\nKEY\n</key>"));
        // Nothing from the provider can make the phone run a program.
        QVERIFY(!conf.contains("script-security") && !conf.contains("\nup "));
        const auto parsed = configs::parse(conf);
        QCOMPARE(parsed.kind, QStringLiteral("openvpn"));
        QCOMPARE(parsed.endpoints.size(), 2);
    }

    void hostileService()
    {
        QVERIFY(!leap::parseService("{}", nullptr));
        QVERIFY(!leap::parseService(R"({"version":3,"gateways":[{"host":"x","ip_address":"evil.example",
            "capabilities":{"transport":[{"type":"openvpn","ports":["443"],"protocols":["udp"]}]}}]})", nullptr));
        leap::Service s = *leap::parseService(R"({"version":3,"gateways":[{"host":"x","ip_address":"192.0.2.1",
            "capabilities":{"transport":[{"type":"openvpn","ports":["443"],"protocols":["udp"]}]}}],
            "openvpn_configuration":{"cipher":"AES-256-GCM\nup /bin/sh","script-security":"2","auth":"SHA512"}})", nullptr);
        const QString conf = leap::openvpnConfig(s, s.gateways, "", "", "");
        QVERIFY(!conf.contains("/bin/sh"));
        QVERIFY(!conf.contains("script-security"));
        QVERIFY(conf.contains("auth SHA512"));
    }

    void wireguard()
    {
        const QString mullvad = "[Interface]\n# Device: Quick Cat\nPrivateKey = aGVsbG8gd29ybGQgaGVsbG8gd29ybGQgaGVsbG8gd29yPQ=\n"
                                "Address = 10.64.1.2/32,fc00:bbbb:bbbb:bb01::1:102/128\nDNS = 10.64.0.1\n\n"
                                "[Peer]\nPublicKey = cGVlciBwdWJsaWMga2V5IHBlZXIgcHVibGljIGtleSA=\nAllowedIPs = 0.0.0.0/0,::0/0\n"
                                "Endpoint = gb-lon-wg-001.relays.mullvad.net:51820\n";
        const auto p = configs::parse(mullvad, "mullvad-gb-lon.conf");
        QCOMPARE(p.kind, QStringLiteral("wireguard"));
        QVERIFY(p.error.isEmpty());
        QCOMPARE(p.endpoints.first().host, QStringLiteral("gb-lon-wg-001.relays.mullvad.net"));
        QCOMPARE(p.endpoints.first().port, QStringLiteral("51820"));
        QCOMPARE(p.suggestedName, QStringLiteral("mullvad-gb-lon"));
        const QString pinned = configs::pinAddresses(mullvad, "wireguard", {{"gb-lon-wg-001.relays.mullvad.net", "141.98.252.130"}});
        QVERIFY(pinned.contains("Endpoint = 141.98.252.130:51820"));
        QVERIFY(!configs::parse("[Interface]\nAddress = 10.0.0.2/32\n[Peer]\nEndpoint = 1.2.3.4:51820\n").error.isEmpty());
        const auto hooks = configs::parse(mullvad + "PostUp = iptables -A FORWARD\n");
        QCOMPARE(hooks.warnings.size(), 1);
        QCOMPARE(configs::interfaceName("Mullvad London"), QStringLiteral("wg-mullvad-lond"));
        QVERIFY(configs::interfaceName("Mullvad London").size() <= 15);
    }

    void openvpn()
    {
        const QString proton = "client\ndev tun\nproto udp\nremote node-uk-01.protonvpn.net 1194\nremote 185.159.157.1 80\n"
                               "auth-user-pass\n<ca>\n-----BEGIN CERTIFICATE-----\nremote evil 1\n-----END CERTIFICATE-----\n</ca>\n";
        const auto p = configs::parse(proton, "uk-01.protonvpn.udp.ovpn");
        QCOMPARE(p.kind, QStringLiteral("openvpn"));
        QCOMPARE(p.endpoints.size(), 2);
        QCOMPARE(p.endpoints[1].port, QStringLiteral("80"));
        QVERIFY(p.needsPassword);
        QVERIFY(!configs::parse("hello").error.isEmpty());
        const QString pinned = configs::pinAddresses(proton, "openvpn", {{"node-uk-01.protonvpn.net", "203.0.113.9"}});
        QVERIFY(pinned.contains("remote 203.0.113.9 1194"));
        QVERIFY(pinned.contains("remote 185.159.157.1 80"));
    }
};

QTEST_GUILESS_MAIN(EngineTest)
#include "engine_test.moc"
