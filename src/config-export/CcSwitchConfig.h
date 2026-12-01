#pragma once

#include <QString>

class CcSwitchConfig
{
public:
    /// Export address under the installation's unique key; the PC supplies its own token.
    static QString toJson(const QString &address, const QString &serverKey);
};
