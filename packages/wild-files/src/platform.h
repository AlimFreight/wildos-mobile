// What the app needs to know about the phone it runs on: reduced motion
// and the user's text size.
#pragma once

#include <QObject>

class QQmlApplicationEngine;

class Platform : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool reducedMotion READ reducedMotion CONSTANT)
    Q_PROPERTY(qreal textScale READ textScale CONSTANT)
    // WILD_APP_PREVIEW=1 draws the boards' status row and home indicator, for
    // screenshots taken outside the shell.
    Q_PROPERTY(bool previewChrome READ previewChrome CONSTANT)
    // WILD_APP_STATE names a screen to open at start ("search", "select",
    // "sort", "rename", "move"), so each one can be checked without driving
    // the app by hand.
    Q_PROPERTY(QString startState READ startState CONSTANT)
public:
    explicit Platform(QObject *parent = nullptr);

    bool reducedMotion() const { return m_reducedMotion; }
    qreal textScale() const { return m_textScale; }
    bool previewChrome() const { return qEnvironmentVariableIntValue("WILD_APP_PREVIEW") == 1; }
    QString startState() const { return qEnvironmentVariable("WILD_APP_STATE"); }

    // WILD_APP_GRAB=file.png saves the first window to that file after
    // WILD_APP_GRAB_DELAY ms (default 1500) and quits, so the app can be
    // checked without a phone or a compositor.
    static void grabIfAsked(QQmlApplicationEngine &engine);

private:
    bool m_reducedMotion = false;
    qreal m_textScale = 1.0;
};
