#pragma once

#include "features/Tool.h"

#include <QObject>
#include "device-settings/DeviceSettings.h"
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class QHttpServer;
class AppPermissions;
class InteractionHistory;
#ifdef Q_OS_ANDROID
class AndroidServiceLink;
#endif

class McpServer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("McpServer is provided by the application")
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString accessToken READ accessToken NOTIFY accessTokenChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY deviceNameChanged)

public:
#ifdef Q_OS_ANDROID
    /// The window mirrors the independent Android MCP service.
    McpServer(AppPermissions &permissions, InteractionHistory &history, const ToolList &tools,
              AndroidServiceLink &link, bool mirror, QObject *parent = nullptr);
#else
    McpServer(AppPermissions &permissions, InteractionHistory &history, const ToolList &tools, QObject *parent = nullptr);
#endif
    ~McpServer() override;

    bool running() const;
    bool starting() const;
    QStringList addresses() const;
    QString error() const;
    QString accessToken() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    QString deviceName() const { return m_settings.name(); }
    Q_INVOKABLE bool saveDeviceName(const QString &name);
    Q_INVOKABLE bool saveAccessToken(const QString &token);
    Q_INVOKABLE bool resetAccessToken();
    Q_INVOKABLE void copyAccessToken() const;
    Q_INVOKABLE bool copyCcSwitchConfig(const QString &address) const;

signals:
    void stateChanged();
    void deviceNameChanged();
    void accessTokenChanged();

private:
    AppPermissions &m_permissions;
    InteractionHistory &m_history;
    const ToolList &m_tools;
#ifdef Q_OS_ANDROID
    AndroidServiceLink &m_link;
    bool m_mirror;
#endif
    std::unique_ptr<QHttpServer> m_server;
    QStringList m_addresses;
    QString m_error;
    DeviceSettings m_settings;
};
