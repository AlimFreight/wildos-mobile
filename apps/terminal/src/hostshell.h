// SPDX-License-Identifier: GPL-3.0-or-later
// A shell on the phone itself rather than in the app's sandbox, from the
// Wild OS runtime's broker. It is only given while Developer options >
// Administrator access is on, and it is the only kind of shell where sudo
// works: nothing inside the sandbox can gain privileges.
#pragma once

namespace hostshell
{

// The master side of a new pseudo terminal running the person's login
// shell, or -1 when the broker says no (the switch is off) or is absent.
int open(int rows, int cols, bool root = false);
// Whether the broker would give one now (Administrator access is on).
bool allowed();

}
