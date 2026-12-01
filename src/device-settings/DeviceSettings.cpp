#include "DeviceSettings.h"

#include <QUuid>

DeviceSettings::DeviceSettings()
    : m_settings(QSettings::IniFormat, QSettings::UserScope, "PhoneMcp", "DeviceProfile")
{
    if (!m_settings.contains("device/id")) {
        m_settings.setValue("device/id", QUuid::createUuid().toString(QUuid::Id128));
        const QString legacy = QSettings("PhoneMcp", "PhoneMcp").value("mcp/accessToken").toString();
        m_settings.setValue("mcp/token", legacy.isEmpty() ? defaultToken() : legacy);
        m_settings.sync();
    }
}

void DeviceSettings::refresh() { m_settings.sync(); }
QString DeviceSettings::defaultToken() { return QStringLiteral("123456"); }
QString DeviceSettings::token() const { return m_settings.value("mcp/token").toString(); }

QString DeviceSettings::serverKey() const
{
    // Stable even if two phones have the same human-readable name, or one is renamed.
    return QStringLiteral("phone-") + m_settings.value("device/id").toString();
}

QString DeviceSettings::name() const
{
    return m_settings.value("device/name", QStringLiteral("手机-") + serverKey().right(6)).toString();
}

bool DeviceSettings::save(const QString &key, const QString &value)
{
    m_settings.setValue(key, value);
    m_settings.sync();
    return m_settings.status() == QSettings::NoError;
}

bool DeviceSettings::saveName(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 48) return false;
    for (const QChar c : trimmed)
        if (c.category() == QChar::Other_Control) return false;
    return save("device/name", trimmed);
}

bool DeviceSettings::saveToken(const QString &token)
{
    // Bearer is sent as an HTTP header: never accept whitespace, control or lossy Latin-1 input.
    if (token.isEmpty() || token.size() > 256) return false;
    for (const QChar c : token)
        if (c.unicode() < 0x21 || c.unicode() > 0x7e) return false;
    return save("mcp/token", token);
}
