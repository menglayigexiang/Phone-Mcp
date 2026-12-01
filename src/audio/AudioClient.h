#pragma once

#include "features/Tool.h"

#include <QLocalSocket>
#include <QPromise>
#include <QTimer>

#include <memory>

class AudioClient : public QObject
{
public:
    AudioClient();
    ~AudioClient() override;
    QFuture<ToolResult> call(const QString &operation, const QJsonObject &args);

private:
    void send();
    void finish(ToolResult reply);
    void fail(const QString &message);

    QLocalSocket m_socket;
    QTimer m_retry;
    QTimer m_timeout;
    QByteArray m_request;
    std::unique_ptr<QPromise<ToolResult>> m_pending;
};

// Runs only inside Android's private audio process.
int runAudioProcess(int argc, char **argv);
