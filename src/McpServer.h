#pragma once

#include <QObject>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class QHttpServer;
class AppPermissions;
class InteractionHistory;
#ifdef Q_OS_ANDROID
class AudioService;
class CameraService;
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

public:
#ifdef Q_OS_ANDROID
    McpServer(AppPermissions &permissions, InteractionHistory &history,
              CameraService &camera, AudioService &audio, QObject *parent = nullptr);
#else
    McpServer(AppPermissions &permissions, InteractionHistory &history, QObject *parent = nullptr);
#endif
    ~McpServer() override;

    bool running() const;
    QStringList addresses() const;
    QString error() const;
    QString accessToken() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void resetAccessToken();
    Q_INVOKABLE void copyAccessToken() const;

signals:
    void stateChanged();
    void accessTokenChanged();

private:
    AppPermissions &m_permissions;
    InteractionHistory &m_history;
#ifdef Q_OS_ANDROID
    CameraService &m_camera;
    AudioService &m_audio;
#endif
    std::unique_ptr<QHttpServer> m_server;
    QStringList m_addresses;
    QString m_error;
    QString m_accessToken;
};
