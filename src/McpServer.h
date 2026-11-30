#pragma once

#include <QObject>
#include <QStringList>
#include <QtQmlIntegration/qqmlintegration.h>

#include <memory>

class QHttpServer;

class McpServer : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running NOTIFY stateChanged)
    Q_PROPERTY(QStringList addresses READ addresses NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(QString accessToken READ accessToken NOTIFY accessTokenChanged)

public:
    explicit McpServer(QObject *parent = nullptr);
    ~McpServer() override;

    bool running() const;
    QStringList addresses() const;
    QString error() const;
    QString accessToken() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void resetAccessToken();
    Q_INVOKABLE void copyAccessToken() const;
    Q_INVOKABLE void requestSmsPermissions();

signals:
    void stateChanged();
    void accessTokenChanged();

private:
    std::unique_ptr<QHttpServer> m_server;
    QStringList m_addresses;
    QString m_error;
    QString m_accessToken;
};
