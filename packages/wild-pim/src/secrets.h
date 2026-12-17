// Account passwords in the login keyring (Secret Service), never in the
// store: items with application=org.wildos.Pim and account=ID. The shell
// opens the login keyring with the PIN (D90); while it is locked a lookup
// fails and the sync waits for the next try.
#pragma once

#include <QString>

namespace secrets
{

bool store(const QString &account, const QString &label, const QString &password);
// Empty if there is none or the keyring is locked.
QString lookup(const QString &account);
void remove(const QString &account);

}
