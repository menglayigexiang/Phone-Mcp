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

public:
    explicit McpServer(QObject *parent = nullptr);
    ~McpServer() override;

    bool running() const;
    QStringList addresses() const;
    QString error() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

signals:
    void stateChanged();

private:
    std::unique_ptr<QHttpServer> m_server;
    QStringList m_addresses;
    QString m_error;
};
