#include "auth.h"

#include "keyring.h"

#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

#include <cstdlib>
#include <cstring>
#include <pwd.h>
#include <security/pam_appl.h>
#include <unistd.h>

namespace {

struct Conversation {
    QByteArray pin;
};

int converse(int count, const struct pam_message **msg, struct pam_response **resp, void *data)
{
    auto *conv = static_cast<Conversation *>(data);
    auto *replies = static_cast<pam_response *>(calloc(size_t(count), sizeof(pam_response)));
    if (!replies) {
        return PAM_BUF_ERR;
    }
    for (int i = 0; i < count; ++i) {
        if (msg[i]->msg_style == PAM_PROMPT_ECHO_OFF || msg[i]->msg_style == PAM_PROMPT_ECHO_ON) {
            replies[i].resp = strdup(conv->pin.constData());
        }
    }
    *resp = replies;
    return PAM_SUCCESS;
}

bool authenticate(const QByteArray &pin)
{
    const passwd *pw = getpwuid(getuid());
    if (!pw) {
        return false;
    }
    Conversation data{pin};
    pam_conv conv{converse, &data};
    pam_handle_t *handle = nullptr;
    if (pam_start("wild-shell", pw->pw_name, &conv, &handle) != PAM_SUCCESS) {
        return false;
    }
    // Authentication only: account checks need root and the session is
    // already open.
    const int rc = pam_authenticate(handle, 0);
    pam_end(handle, rc);
    return rc == PAM_SUCCESS;
}

} // namespace

Auth::Auth(QObject *parent)
    : QObject(parent)
{
}

void Auth::check(const QString &pin)
{
    run(pin, true);
}

void Auth::verify(const QString &pin)
{
    run(pin, false);
}

void Auth::run(const QString &pin, bool unlock)
{
    if (m_busy) {
        return;
    }
    m_busy = true;
    emit busyChanged();
    const QByteArray bytes = pin.toUtf8();
    // The desktop dev window (tools/dev-shell.sh) has no user account for PAM
    // to check, so it compares against a PIN it is given instead.
    const QByteArray devPin = qgetenv("WILD_SHELL_DEV_PIN");
    auto future = QtConcurrent::run([bytes, devPin] {
        return devPin.isEmpty() ? authenticate(bytes) : bytes == devPin;
    });
    auto *watcher = new QFutureWatcher<bool>(this);
    connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher, pin, unlock] {
        m_busy = false;
        emit busyChanged();
        if (!unlock) {
            emit verified(watcher->result());
        } else if (watcher->result()) {
            if (m_keyring) {
                m_keyring->open(pin);
            }
            emit succeeded();
        } else {
            emit failed();
        }
        watcher->deleteLater();
    });
    watcher->setFuture(future);
}
