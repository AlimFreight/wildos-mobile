// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2026 Wild OS
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Helpers QML needs from C++: Angelfish's UrlUtils (lib/urlutils.h), and
// what Kirigami and KDE Frameworks gave Angelfish (the clipboard, sizes,
// the files offered for upload).

#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

class Web : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QUrl initialUrl READ initialUrl CONSTANT)
    Q_PROPERTY(QString privacyScript READ privacyScript CONSTANT)
    // Measuring (docs: apps/browser/README.md): WILD_BROWSER_T0 is the
    // launch time in ms since the epoch, WILD_BROWSER_MEASURE a list of
    // addresses to load one after another in the first tab.
    Q_PROPERTY(QStringList measureUrls READ measureUrls CONSTANT)
    // With WILD_BROWSER_MEASURE_TABS=1 each address opens in a tab of its own.
    Q_PROPERTY(bool measureTabs READ measureTabs CONSTANT)

public:
    using QObject::QObject;
    static QUrl s_initialUrl;
    QUrl initialUrl() const { return s_initialUrl; }
    QString privacyScript() const;

    // What was typed in the address bar: an address when it looks like one,
    // otherwise a search with the chosen engine.
    Q_INVOKABLE QString fromInput(const QString &input) const;
    // example.com for https://www.example.com/path, as the address bar shows it.
    Q_INVOKABLE QString displayHost(const QUrl &url) const;
    Q_INVOKABLE QString host(const QUrl &url) const { return url.host(); }
    Q_INVOKABLE QString site(const QUrl &url) const;
    Q_INVOKABLE void copy(const QString &text) const;
    Q_INVOKABLE QString formatSize(qint64 bytes) const;
    // Files in Downloads, newest first, for the page's file picker.
    Q_INVOKABLE QVariantList uploadableFiles() const;
    QStringList measureUrls() const;
    bool measureTabs() const { return qEnvironmentVariableIntValue("WILD_BROWSER_MEASURE_TABS") == 1; }
    // Prints "measure: WHAT MS" (ms since WILD_BROWSER_T0) when measuring.
    Q_INVOKABLE void measure(const QString &what) const;
};
