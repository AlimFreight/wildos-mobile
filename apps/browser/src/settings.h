// SPDX-FileCopyrightText: 2026 Wild OS
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QSettings>
#include <QStringList>
#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

// What Angelfish kept in KConfig (angelfishsettings.kcfg), in a QSettings
// file in the app's home. Only the settings Browser shows are here.
class BrowserSettings : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Settings)
    QML_SINGLETON

    Q_PROPERTY(QString searchEngine READ searchEngine WRITE setSearchEngine NOTIFY changed)
    Q_PROPERTY(QVariantList searchEngines READ searchEngines CONSTANT)
    Q_PROPERTY(bool httpsOnly READ httpsOnly WRITE setHttpsOnly NOTIFY changed)
    Q_PROPERTY(bool blockThirdPartyCookies READ blockThirdPartyCookies WRITE setBlockThirdPartyCookies NOTIFY changed)
    Q_PROPERTY(bool blockAds READ blockAds WRITE setBlockAds NOTIFY changed)
    Q_PROPERTY(bool fingerprinting READ fingerprinting WRITE setFingerprinting NOTIFY changed)
    Q_PROPERTY(bool javascript READ javascript WRITE setJavascript NOTIFY changed)
    Q_PROPERTY(bool restoreTabs READ restoreTabs WRITE setRestoreTabs NOTIFY changed)

public:
    static BrowserSettings *instance();
    static BrowserSettings *create(QQmlEngine *, QJSEngine *) { return instance(); }

    QString searchEngine() const;
    void setSearchEngine(const QString &id);
    QVariantList searchEngines() const;
    // The address for a search with the chosen engine.
    Q_INVOKABLE QString searchUrl(const QString &terms) const;
    // The chosen engine's own address, used as the home page.
    Q_INVOKABLE QString searchHome() const;
    Q_INVOKABLE QString searchName() const;

    bool httpsOnly() const { return value("privacy/httpsOnly", true); }
    void setHttpsOnly(bool on) { set("privacy/httpsOnly", on); }
    bool blockThirdPartyCookies() const { return value("privacy/blockThirdPartyCookies", true); }
    void setBlockThirdPartyCookies(bool on) { set("privacy/blockThirdPartyCookies", on); }
    bool blockAds() const { return value("privacy/blockAds", true); }
    void setBlockAds(bool on) { set("privacy/blockAds", on); }
    bool fingerprinting() const { return value("privacy/fingerprinting", true); }
    void setFingerprinting(bool on) { set("privacy/fingerprinting", on); }
    bool javascript() const { return value("web/javascript", true); }
    void setJavascript(bool on) { set("web/javascript", on); }
    bool restoreTabs() const { return value("tabs/restore", true); }
    void setRestoreTabs(bool on) { set("tabs/restore", on); }

    // Camera and microphone answers per site. QtWebEngine 6.8 keeps only
    // location and notification answers itself, so these live here:
    // "allow", "block" or "" (ask). Never kept for private tabs.
    Q_INVOKABLE QString sitePermission(const QString &site, const QString &what) const;
    Q_INVOKABLE void setSitePermission(const QString &site, const QString &what, const QString &answer);

    QSettings &store() { return m_settings; }

signals:
    void changed();

private:
    explicit BrowserSettings(QObject *parent = nullptr);
    bool value(const char *key, bool fallback) const { return m_settings.value(key, fallback).toBool(); }
    void set(const char *key, bool on);
    QSettings m_settings;
};
