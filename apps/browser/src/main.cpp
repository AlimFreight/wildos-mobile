// SPDX-FileCopyrightText: 2019 Jonah Brüchert <jbb.prv@gmx.de>
// SPDX-FileCopyrightText: 2021 Carson Black <uhhadd@gmail.com>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: LGPL-2.0-or-later

// Start-up from KDE Angelfish's src/main.cpp, without KAboutData, KCrash
// (a crash reporter), KDBusService and Kirigami.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QUrl>
#include <QtWebEngineQuick>

#include <QSocketNotifier>

#include <csignal>
#include <fcntl.h>
#include <unistd.h>

#include "filterlists.h"
#include "web.h"

namespace {

// What Chromium would otherwise fetch or report on its own, with nobody
// asking. QtWebEngine already leaves out Google's services (Safe Browsing,
// sync, translation, crash upload, usage statistics, field trials); these
// switch off what is left that can be switched off. docs and the app's
// README list what remains.
const char *kQuietFlags =
    " --disable-background-networking"
    " --disable-component-update"
    " --disable-domain-reliability"
    " --disable-breakpad"
    " --no-pings"
    " --dns-prefetch-disable"
    " --no-default-browser-check"
    " --webrtc-ip-handling-policy=default_public_interface_only"
    " --disable-features=NetworkTimeServiceQuerying,OptimizationHints,MediaRouter,AutofillServerCommunication,"
    "InterestFeedContentSuggestions,Translate,CertificateTransparencyComponentUpdater,SpareRendererForSitePerProcess";

// Chromium on Linux lays pages out as a desktop does: it ignores
// <meta name="viewport">, so a site written for phones gets no
// width=device-width and one without the tag is not shrunk to fit. With
// --enable-viewport QtWebEngine also turns on the viewport meta tag,
// shrink to fit, the mobile viewport style and resizes read as rotations,
// which is what Chrome on Android runs with. --touch-events=enabled gives
// pages ontouchstart and touch points from the start; left on auto it
// depends on whether Qt has seen the touchscreen when the engine starts,
// and sites that find no touch serve their desktop layout.
const char *kPhoneFlags =
    " --enable-viewport"
    " --touch-events=enabled";

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    flags += kQuietFlags;
    flags += kPhoneFlags;
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags);
    // Pages draw dialogs with Browser's own sheets; the fallback ones Qt
    // would load from Quick Controls are never used.
    qputenv("QTWEBENGINE_DIALOG_SET", "QtQuickControls2");
    QtWebEngineQuick::initialize();

    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("browser"));
    app.setApplicationDisplayName(QStringLiteral("Browser"));
    app.setApplicationVersion(QStringLiteral(BROWSER_VERSION));
    // The window's Wayland app id, so the shell knows which app it is.
    QGuiApplication::setDesktopFileName(QStringLiteral("org.wildos.Browser"));
    // The bundle's own Qt plugins: website location through the broker.
    QCoreApplication::addLibraryPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../lib/plugins"));

    if (argc > 1) {
        const QUrl url = QUrl::fromUserInput(QString::fromLocal8Bit(argv[argc - 1]));
        if (url.isValid() && (url.scheme() == u"https" || url.scheme() == u"http")) {
            Web::s_initialUrl = url;
        }
    }

    // Quit cleanly on SIGTERM (the runtime's stop, the freezer's kill), so
    // tabs, cookies and the blocked count are saved. The handler only writes
    // to a pipe: quitting from inside a signal handler deadlocks in Qt's
    // Wayland code (it did in the emulator), so the event loop does it.
    static int quitPipe[2] = {-1, -1};
    if (::pipe2(quitPipe, O_CLOEXEC | O_NONBLOCK) == 0) {
        auto *notifier = new QSocketNotifier(quitPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, &QCoreApplication::quit);
        struct sigaction sa = {};
        sa.sa_handler = [](int) {
            const char c = 1;
            [[maybe_unused]] auto n = ::write(quitPipe[1], &c, 1);
        };
        sigemptyset(&sa.sa_mask);
        for (int sig : {SIGTERM, SIGINT, SIGHUP}) {
            sigaction(sig, &sa, nullptr);
        }
    }

    FilterLists::instance()->start();

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("WildBrowser", "Main");
    return app.exec();
}
