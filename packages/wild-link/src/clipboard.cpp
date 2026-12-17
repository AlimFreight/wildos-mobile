#include "clipboard.h"
#include "modules.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QSocketNotifier>

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <wayland-client.h>

namespace {
constexpr int MaxBytes = 64 * 1024;

wl_seat *seat()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return app ? app->seat() : nullptr;
}

void flush()
{
    auto *app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (app && app->display()) {
        wl_display_flush(app->display());
    }
}

const QStringList TEXT_TYPES = {"text/plain;charset=utf-8", "text/plain", "UTF8_STRING", "STRING", "TEXT"};
} // namespace

LinkDevice::LinkDevice(struct ::zwlr_data_control_device_v1 *object, Clipboard *clipboard)
    : QtWayland::zwlr_data_control_device_v1(object)
    , m_clipboard(clipboard)
{
}

LinkDevice::~LinkDevice()
{
    qDeleteAll(m_offers);
    destroy();
}

void LinkDevice::zwlr_data_control_device_v1_data_offer(struct ::zwlr_data_control_offer_v1 *id)
{
    m_offers.insert(id, new LinkOffer(id));
}

void LinkDevice::zwlr_data_control_device_v1_selection(struct ::zwlr_data_control_offer_v1 *id)
{
    LinkOffer *chosen = id ? m_offers.take(id) : nullptr;
    qDeleteAll(m_offers);
    m_offers.clear();
    if (chosen) {
        m_clipboard->offered(chosen);
    }
}

void LinkDevice::zwlr_data_control_device_v1_finished()
{
    qDeleteAll(m_offers);
    m_offers.clear();
}

LinkSource::LinkSource(struct ::zwlr_data_control_source_v1 *object, const QByteArray &text, Clipboard *clipboard)
    : QtWayland::zwlr_data_control_source_v1(object)
    , m_text(text)
    , m_clipboard(clipboard)
{
}

void LinkSource::zwlr_data_control_source_v1_send(const QString &, int32_t fd)
{
    // Small enough to write in one go; the reader is another app.
    const int flags = fcntl(fd, F_GETFL);
    fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
    qsizetype done = 0;
    while (done < m_text.size()) {
        const ssize_t n = write(fd, m_text.constData() + done, size_t(m_text.size() - done));
        if (n <= 0) {
            break;
        }
        done += n;
    }
    close(fd);
}

void LinkSource::zwlr_data_control_source_v1_cancelled()
{
    m_clipboard->sourceCancelled(this);
}

Clipboard::Clipboard(QObject *parent)
    : QObject(parent)
{
    if (QGuiApplication::platformName() != QLatin1String("wayland")) {
        qWarning("wild-link-agent: not on Wayland, so no shared clipboard");
        return;
    }
    m_manager = std::make_unique<LinkDataControl>();
    connect(m_manager.get(), &LinkDataControl::activeChanged, this, &Clipboard::bind);
    QTimer::singleShot(0, this, &Clipboard::bind);
}

Clipboard::~Clipboard() = default;

void Clipboard::bind()
{
    if (m_device || !m_manager || !m_manager->isActive() || !seat()) {
        return;
    }
    m_device = std::make_unique<LinkDevice>(m_manager->get_data_device(seat()), this);
}

void Clipboard::offered(LinkOffer *offer)
{
    std::unique_ptr<LinkOffer> owned(offer);
    const bool secret = offer->types.contains(QLatin1String("x-kde-passwordManagerHint"));
    QString type;
    for (const QString &t : TEXT_TYPES) {
        if (offer->types.contains(t)) {
            type = t;
            break;
        }
    }
    if (type.isEmpty()) {
        return;
    }
    int fds[2];
    if (pipe2(fds, O_CLOEXEC | O_NONBLOCK) != 0) {
        return;
    }
    offer->receive(type, fds[1]);
    close(fds[1]);
    flush();
    auto *buffer = new QByteArray;
    auto *notifier = new QSocketNotifier(fds[0], QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this, notifier, buffer, secret, fd = fds[0]] {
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
        const QString text = QString::fromUtf8(buffer->left(MaxBytes));
        delete buffer;
        if (text.isEmpty() || text == m_text) {
            return;
        }
        m_text = text;
        const bool code = looksLikeCode(text);
        m_sensitive = secret || code;
        if (text == m_ours) {
            return;
        }
        m_ours.clear();
        emit copied(text, secret, code);
    });
}

void Clipboard::set(const QString &text, bool sensitive)
{
    if (!m_manager || !m_device || text.isEmpty()) {
        return;
    }
    m_ours = text;
    m_source = std::make_unique<LinkSource>(m_manager->create_data_source(), text.toUtf8(), this);
    for (const QString &t : TEXT_TYPES) {
        m_source->offer(t);
    }
    if (sensitive) {
        m_source->offer(QStringLiteral("x-kde-passwordManagerHint"));
        QTimer::singleShot(30 * 1000, this, [this, text] { clearIfStill(text); });
    }
    m_device->set_selection(m_source->object());
    flush();
}

void Clipboard::clearIfStill(const QString &text)
{
    if (m_text == text && m_device) {
        m_device->set_selection(nullptr);
        m_source.reset();
        m_text.clear();
        flush();
    }
}

void Clipboard::sourceCancelled(LinkSource *source)
{
    if (m_source.get() == source) {
        m_source.reset();
    }
}
