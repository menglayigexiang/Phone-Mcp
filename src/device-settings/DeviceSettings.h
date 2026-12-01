#pragma once

#include <QSettings>

/// Per-installation identity and credential shared by the UI and the service process.
class DeviceSettings
{
public:
    DeviceSettings();
    /// Import completed atomic writes from the other process before serving a request.
    void refresh();
    QString name() const;
    QString token() const;
    QString serverKey() const;
    /// Persist a nonempty display name or HTTP Bearer credential; false leaves invalid input unused.
    bool saveName(const QString &name);
    bool saveToken(const QString &token);
    static QString defaultToken();

private:
    bool save(const QString &key, const QString &value);
    QSettings m_settings;
};
