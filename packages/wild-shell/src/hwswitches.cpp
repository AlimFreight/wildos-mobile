#include "hwswitches.h"

#include "power.h"
#include "system.h"

#include <QDir>
#include <QLoggingCategory>
#include <QSocketNotifier>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

Q_LOGGING_CATEGORY(lcSwitches, "wild.shell.switches")

#ifndef ABS_SND_PROFILE
#define ABS_SND_PROFILE 0x22
#endif
// The slider's positions as the kernel names them (SND_PROFILE_*).
static constexpr int ProfileSilent = 0;
static constexpr int ProfileVibrate = 1;

static bool hasBit(int fd, int type, int code, int max)
{
    unsigned char bits[(KEY_MAX + 7) / 8] = {};
    if (ioctl(fd, EVIOCGBIT(type, (max + 7) / 8), bits) < 0) {
        return false;
    }
    return bits[code / 8] & (1 << (code % 8));
}

HardwareSwitches::HardwareSwitches(System *system, Power *power, QObject *parent)
    : QObject(parent)
    , m_system(system)
    , m_power(power)
{
    const QDir input(QStringLiteral("/dev/input"));
    for (const QString &name : input.entryList({QStringLiteral("event*")}, QDir::System)) {
        open(input.filePath(name));
    }
}

HardwareSwitches::~HardwareSwitches()
{
    qDeleteAll(m_notifiers);
    for (int fd : std::as_const(m_fds)) {
        ::close(fd);
    }
}

void HardwareSwitches::open(const QString &node)
{
    // udev gives the person at the phone these nodes (uaccess); others
    // stay closed to the shell, which is fine.
    const int fd = ::open(node.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        return;
    }
    const bool slider = hasBit(fd, 0, EV_ABS, EV_MAX) && hasBit(fd, EV_ABS, ABS_SND_PROFILE, ABS_MAX);
    const bool lidSwitch = hasBit(fd, 0, EV_SW, EV_MAX) && hasBit(fd, EV_SW, SW_LID, SW_MAX);
    if (!slider && !lidSwitch) {
        ::close(fd);
        return;
    }
    qCInfo(lcSwitches, "%s: %s", qPrintable(node), slider ? "ringer slider" : "lid switch");
    // The slider is where it is: the ringer follows it from the start, as
    // a phone with one does.
    if (slider) {
        input_absinfo abs = {};
        if (ioctl(fd, EVIOCGABS(ABS_SND_PROFILE), &abs) == 0) {
            soundProfile(abs.value);
        }
    }
    m_fds << fd;
    auto *notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this, fd] { readEvents(fd); });
    m_notifiers << notifier;
}

void HardwareSwitches::readEvents(int fd)
{
    input_event ev[16];
    for (;;) {
        const ssize_t n = ::read(fd, ev, sizeof(ev));
        if (n <= 0) {
            return;
        }
        for (size_t i = 0; i < size_t(n) / sizeof(input_event); ++i) {
            if (ev[i].type == EV_ABS && ev[i].code == ABS_SND_PROFILE) {
                soundProfile(ev[i].value);
            } else if (ev[i].type == EV_SW && ev[i].code == SW_LID) {
                lid(ev[i].value != 0);
            }
        }
    }
}

void HardwareSwitches::soundProfile(int value)
{
    const QString mode = value == ProfileSilent ? QStringLiteral("silent")
        : value == ProfileVibrate ? QStringLiteral("vibrate")
        : QStringLiteral("ring");
    if (mode == m_system->ringer()) {
        return;
    }
    qCInfo(lcSwitches, "slider: %s", qPrintable(mode));
    m_system->setRinger(mode);
}

void HardwareSwitches::lid(bool closed)
{
    qCInfo(lcSwitches, "lid %s", closed ? "closed" : "opened");
    if (closed) {
        m_power->turnScreenOff();
    } else {
        m_power->turnScreenOn();
    }
}
