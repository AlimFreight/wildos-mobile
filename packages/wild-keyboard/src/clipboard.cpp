#include "clipboard.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QSocketNotifier>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-client.h>

Q_LOGGING_CATEGORY(lcClip, "wild.keyboard.clipboard")

namespace {
constexpr int MaxClips = 12;
constexpr int MaxBytes = 64 * 1024;

wl_seat *seat()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->seat() : nullptr;
}

wl_display *display()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->display() : nullptr;
}
} // namespace

DataDevice::DataDevice(struct ::zwlr_data_control_device_v1 *object, Clipboard *clipboard)
    : QtWayland::zwlr_data_control_device_v1(object)
    , m_clipboard(clipboard)
{
}

DataDevice::~DataDevice()
{
    qDeleteAll(m_offers);
    destroy();
}

void DataDevice::zwlr_data_control_device_v1_data_offer(struct ::zwlr_data_control_offer_v1 *id)
{
    m_offers.insert(id, new DataOffer(id));
}

void DataDevice::zwlr_data_control_device_v1_selection(struct ::zwlr_data_control_offer_v1 *id)
{
    // Every offer but this one is spent; the selection's is read, then goes.
    DataOffer *chosen = id ? m_offers.take(id) : nullptr;
    qDeleteAll(m_offers);
    m_offers.clear();
    if (chosen) {
        m_clipboard->offered(chosen);
    }
}

void DataDevice::zwlr_data_control_device_v1_finished()
{
    qDeleteAll(m_offers);
    m_offers.clear();
}

Clipboard::Clipboard(QObject *parent)
    : QObject(parent)
{
    m_expiry.setInterval(60 * 1000);
    connect(&m_expiry, &QTimer::timeout, this, &Clipboard::expire);
    if (QGuiApplication::platformName() != QLatin1String("wayland")) {
        return;
    }
    m_manager = std::make_unique<DataControlManager>();
    connect(m_manager.get(), &DataControlManager::activeChanged, this, &Clipboard::bind);
    QTimer::singleShot(0, this, &Clipboard::bind);
}

Clipboard::~Clipboard() = default;

void Clipboard::bind()
{
    if (m_device || !m_manager || !m_manager->isActive() || !seat()) {
        return;
    }
    m_device = std::make_unique<DataDevice>(m_manager->get_data_device(seat()), this);
}

void Clipboard::offered(DataOffer *offer)
{
    std::unique_ptr<DataOffer> owned(offer);
    // A password manager says so (KeePassXC, KDE); a password field on
    // screen says so too.
    if (m_sensitive || offer->types.contains(QLatin1String("x-kde-passwordManagerHint"))) {
        return;
    }
    QString type;
    for (const char *t : {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "STRING", "TEXT"}) {
        if (offer->types.contains(QLatin1String(t))) {
            type = QLatin1String(t);
            break;
        }
    }
    if (type.isEmpty()) {
        return; // a picture or a file: nothing the keyboard could type
    }
    int fds[2];
    if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) {
        return;
    }
    offer->receive(type, fds[1]);
    close(fds[1]);
    if (wl_display *d = display()) {
        wl_display_flush(d);
    }
    // Read as it comes, without holding up the keyboard.
    auto *buffer = new QByteArray;
    auto *notifier = new QSocketNotifier(fds[0], QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this, notifier, buffer, fd = fds[0]] {
        char chunk[4096];
        const ssize_t n = read(fd, chunk, sizeof chunk);
        if (n > 0 && buffer->size() < MaxBytes) {
            buffer->append(chunk, int(n));
            return;
        }
        if (n < 0 && errno == EAGAIN) {
            return;
        }
        notifier->setEnabled(false);
        notifier->deleteLater();
        close(fd);
        add(QString::fromUtf8(buffer->left(MaxBytes)));
        delete buffer;
    });
}

void Clipboard::add(const QString &text)
{
    if (text.trimmed().isEmpty()) {
        return;
    }
    for (int i = 0; i < m_clips.size(); ++i) {
        if (m_clips[i].text == text) {
            m_clips.removeAt(i);
            break;
        }
    }
    m_clips.prepend({text, QDateTime::currentDateTimeUtc()});
    while (m_clips.size() > MaxClips) {
        m_clips.removeLast();
    }
    m_expiry.start();
    emit clipsChanged();
}

void Clipboard::expire()
{
    const QDateTime cut = QDateTime::currentDateTimeUtc().addSecs(-60LL * m_keepMinutes);
    const qsizetype before = m_clips.size();
    m_clips.removeIf([&cut](const Clip &c) { return c.at < cut; });
    if (m_clips.isEmpty()) {
        m_expiry.stop();
    }
    if (m_clips.size() != before) {
        emit clipsChanged();
    }
}

QStringList Clipboard::clips() const
{
    QStringList out;
    for (const Clip &c : m_clips) {
        out << c.text;
    }
    return out;
}

void Clipboard::setKeepMinutes(int minutes)
{
    m_keepMinutes = qBound(1, minutes, 24 * 60);
    expire();
}

void Clipboard::remove(int index)
{
    if (index >= 0 && index < m_clips.size()) {
        m_clips.removeAt(index);
        emit clipsChanged();
    }
}

void Clipboard::clear()
{
    m_clips.clear();
    m_expiry.stop();
    emit clipsChanged();
}
