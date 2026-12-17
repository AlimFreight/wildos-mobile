// Phone numbers as people type them ("07700 900456", "+44 7700 900456",
// "0044-7700-900456") must find the same contact. Android compares the last
// seven to eleven digits; this keeps the last nine, which tells numbers in
// one country apart and survives the trunk prefix and the country code.
#pragma once

#include <QString>

namespace numbers
{

// Digits only, with a leading + kept; empty if there are no digits.
QString digits(const QString &number);
// The lookup key: the last nine digits, or all of them if fewer.
QString key(const QString &number);

}
