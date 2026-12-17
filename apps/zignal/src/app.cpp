#include "app.h"

#include "branding.h"
#include "engine.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJSEngine>
#include <QStandardPaths>
#include <QTimer>

extern "C" {
unsigned char *zg_qr(const char *text, unsigned int *size);
void zg_free(unsigned char *ptr, unsigned int size);
}

QString Branding::appName() const { return QStringLiteral(ZIGNAL_APP_NAME); }
QString Branding::appId() const { return QStringLiteral(ZIGNAL_APP_ID); }
QString Branding::version() const { return QStringLiteral(ZIGNAL_APP_VERSION); }

namespace {
Shell *s_shell = nullptr;
}

Shell::Shell(QObject *parent) : QObject(parent)
{
    s_shell = this;
    // wildos-perfd freezes an app 10 s after it leaves the screen; hand back
    // to the receiver before that, so messages keep arriving.
    m_away = new QTimer(this);
    m_away->setSingleShot(true);
    m_away->setInterval(5000);
    connect(m_away, &QTimer::timeout, this, [this] {
        if (!m_busy) {
            handBack();
        }
    });
    if (qGuiApp) {
        connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState s) {
            if (s == Qt::ApplicationActive) {
                m_away->stop();
            } else if (!m_receiver) {
                m_away->start();
            }
        });
    }
}

void Shell::setBusy(bool b)
{
    if (m_busy != b) {
        m_busy = b;
        emit busyChanged();
    }
}

void Shell::handBack()
{
    if (!m_receiver) {
        emit handBackRequested();
    }
}

void Shell::releaseApp()
{
    SignalEngine::instance()->stop();
    QDBusConnection::sessionBus().unregisterService(QStringLiteral(ZIGNAL_APP_ID));
}

void Shell::reclaimApp()
{
    QDBusConnection::sessionBus().registerService(QStringLiteral(ZIGNAL_APP_ID));
    SignalEngine::instance()->restart();
}

// The runtime copied the shared files into ~/Shared/STAMP; text comes as
// shared.txt.
void Shell::setShareDir(const QString &dir)
{
    m_shared.clear();
    m_sharedText.clear();
    const QDir d(dir);
    for (const QFileInfo &fi : d.entryInfoList(QDir::Files, QDir::Name)) {
        if (fi.fileName() == u"shared.txt") {
            QFile f(fi.absoluteFilePath());
            if (f.open(QIODevice::ReadOnly)) {
                m_sharedText = QString::fromUtf8(f.readAll()).trimmed();
            }
            continue;
        }
        m_shared << QVariantMap{{"path", fi.absoluteFilePath()}, {"name", fi.fileName()}};
    }
    emit sharedChanged();
}

void Shell::clearShared()
{
    m_shared.clear();
    m_sharedText.clear();
    emit sharedChanged();
}

Shell *Shell::instance()
{
    return s_shell;
}

void Shell::setVisibleThread(const QString &t)
{
    if (m_visibleThread != t) {
        m_visibleThread = t;
        emit visibleThreadChanged();
    }
}

void Shell::requestThread(const QString &thread)
{
    m_openThread = thread;
    emit openThreadChanged();
    emit raiseRequested();
}

QUrl Shell::qrCode(const QString &text) const
{
    unsigned int size = 0;
    const QByteArray utf8 = text.toUtf8();
    unsigned char *modules = zg_qr(utf8.constData(), &size);
    if (!modules) {
        return {};
    }
    // A four module quiet zone, as scanners expect.
    const int q = 4;
    QString path;
    for (unsigned int y = 0; y < size; ++y) {
        for (unsigned int x = 0; x < size; ++x) {
            if (modules[y * size + x]) {
                path += QStringLiteral("M%1 %2h1v1h-1z").arg(x + q).arg(y + q);
            }
        }
    }
    zg_free(modules, size);
    const int side = int(size) + 2 * q;
    const QString svg = QStringLiteral("<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 %1 %1' "
                                       "shape-rendering='crispEdges'><rect width='%1' height='%1' fill='#fff'/>"
                                       "<path fill='#0b0c0f' d='%2'/></svg>")
                            .arg(side)
                            .arg(path);
    return QUrl(QStringLiteral("data:image/svg+xml;base64,") + QString::fromLatin1(svg.toUtf8().toBase64()));
}

// Through the portal: the sandbox has no other way out to a browser.
void Shell::openUrl(const QUrl &url) const
{
    QDBusMessage call = QDBusMessage::createMethodCall("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                                                       "org.freedesktop.portal.OpenURI", "OpenURI");
    call << QString() << url.toString() << QVariantMap{};
    QDBusConnection::sessionBus().asyncCall(call);
}

QString Shell::readClipboard() const
{
    return QGuiApplication::clipboard()->text();
}

void Shell::removeVoiceNote(const QString &path) const
{
    const QFileInfo fi(path);
    if (fi.absolutePath() == QDir::home().filePath(QStringLiteral("voice"))) {
        QFile::remove(fi.absoluteFilePath());
    }
}
