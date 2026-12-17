#pragma once

// Wild.Platform: the QML side of platform level 1 for apps (docs/platform.md).
// Camera, microphone and location reach a sandboxed app only through the
// runtime's broker; these types speak to it and turn the person's answer
// into something QML can bind to.

#include <QFile>
#include <QJsonObject>
#include <QList>
#include <QVariantMap>
#include <QObject>
#include <QSocketNotifier>
#include <QtQml/qqmlregistration.h>

#include <functional>

// Sends one request to the broker on a thread of its own (the prompt can
// stay up for minutes) and calls back on the object's thread with the
// reply and any file descriptor that came with it (-1 if none).
void brokerCall(QObject *context, const QJsonObject &request,
                const std::function<void(const QJsonObject &, int)> &done);
void brokerCallFds(QObject *context, const QJsonObject &request,
                   const std::function<void(const QJsonObject &, const QList<int> &)> &done);

class Platform : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString appId READ appId CONSTANT)
    Q_PROPERTY(int level READ level CONSTANT)
    Q_PROPERTY(bool sandboxed READ sandboxed CONSTANT)
    // Started as the background receiver (wild-apps run --background).
    Q_PROPERTY(bool inBackground READ inBackground CONSTANT)
public:
    using QObject::QObject;
    QString appId() const;
    int level() const;
    bool sandboxed() const;
    bool inBackground() const { return qEnvironmentVariableIsSet("WILD_BACKGROUND"); }

    // Asks for camera, microphone or location ahead of using it, with the
    // sentence shown under the prompt ("It asked because you tapped
    // Record."). answered() gives once, while-using or deny.
    Q_INVOKABLE void request(const QString &resource, const QString &reason);

    // Hands back to the app's background receiver: release the app id on
    // the bus first, then call this; receiverStarted() says whether it runs.
    Q_INVOKABLE void startReceiver();

signals:
    void answered(const QString &resource, const QString &answer);
    void receiverStarted(bool running);
};

// Records the microphone into a WAV file in the app's home.
class Microphone : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool recording READ recording NOTIFY changed)
    Q_PROPERTY(bool starting READ starting NOTIFY changed)
    // denied, switched-off (quick controls), absent (no microphone), failed
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(qreal seconds READ seconds NOTIFY changed)
    Q_PROPERTY(QString file READ file NOTIFY changed)
public:
    using QObject::QObject;
    ~Microphone() override;
    bool recording() const { return m_notifier != nullptr; }
    bool starting() const { return m_starting; }
    QString error() const { return m_error; }
    qreal seconds() const { return m_bytes / 96000.0; }
    QString file() const { return m_file.fileName(); }

    Q_INVOKABLE void start(const QString &fileName, const QString &reason);
    Q_INVOKABLE void stop();

signals:
    void changed();
    void finished(const QString &file);

private:
    void readSome();
    void writeHeader();

    bool m_starting = false;
    QString m_error;
    QFile m_file;
    qint64 m_bytes = 0;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
};

// One position, as accurate as the phone can give.
class Location : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool watching READ watching NOTIFY changed)
public:
    using QObject::QObject;
    ~Location() override;
    bool busy() const { return m_busy; }
    bool watching() const { return m_watchFd >= 0; }
    // One fix (level 1).
    Q_INVOKABLE void request(const QString &reason);
    // Level 2: fixes as they come, at most one every intervalMs, until
    // stop() or the app closes; one answer from the person covers the
    // watch. accuracy: exact, street, city or country. While the app is
    // frozen off screen nothing arrives; the newest fix comes on its return.
    Q_INVOKABLE void watch(const QString &reason, int intervalMs = 1000, const QString &accuracy = "exact");
    Q_INVOKABLE void stop();

signals:
    void changed();
    void located(double latitude, double longitude, double accuracy);
    // Every fix of a watch, with speed (m/s) and heading (degrees) when
    // known (-1 when not).
    void updated(double latitude, double longitude, double accuracy, double speed, double heading);
    // denied, switched-off, absent
    void failed(const QString &error);

private:
    bool m_busy = false;
    int m_watchFd = -1;
};

// Level 2: the platform voice (speech-dispatcher, eSpeak NG today). Needs
// the audio permission. important interrupts what is being said.
//   Speech { id: voice }   voice.say("In 200 metres, turn left", "en-GB")
class Speech : public QObject
{
    Q_OBJECT
    QML_ELEMENT
public:
    using QObject::QObject;
    Q_INVOKABLE void say(const QString &text, const QString &locale = QString(), bool important = false,
                         int rate = 0);
    Q_INVOKABLE void stop();

signals:
    // denied (no audio permission), absent (no speech service), failed
    void failed(const QString &error);
};

// Files at first use: the platform's picker, outside the sandbox. What the
// person picks comes back as open files ("file:///proc/self/fd/N" urls
// that QFile, Image and the rest open like any path) for as long as this
// object lives or until release(); nothing else of their folders is seen.
//   FilePicker { id: picker; onPicked: (urls, names) => send(urls) }
//   picker.open({ mode: "open-multiple", suffixes: ["jpg", "png"] })
// mode: open, open-multiple, folder, save (name: a suggested file name).
// keep (folders): offer "Keep access", and the folder is in the sandbox at
// its own path from the next start on.
class FilePicker : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    using QObject::QObject;
    ~FilePicker() override;
    bool busy() const { return m_busy; }
    Q_INVOKABLE void open(const QVariantMap &options);
    Q_INVOKABLE void release();

signals:
    void changed();
    void picked(const QStringList &urls, const QStringList &names, bool kept);
    // cancelled, busy, absent (no picker), failed, not-sandboxed
    void failed(const QString &error);

private:
    bool m_busy = false;
    QList<int> m_fds;
};
