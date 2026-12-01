#include "AudioClient.h"
#include "AudioService.h"

#include <QDir>
#include <QJniObject>
#include <QJsonDocument>
#include <QLocalServer>
#include <QStandardPaths>
#include <QtCore/private/qandroidextras_p.h>

namespace {
QString socketPath()
{
    const QDir directory(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    directory.mkpath(".");
    return directory.filePath("mcp-audio.sock");
}

bool bindService(bool bind)
{
    const auto context = QNativeInterface::QAndroidApplication::context();
    return context.isValid() && QJniObject::callStaticMethod<jboolean>(
        "com/phonemcp/app/AudioWorkerService", "setBound", "(Landroid/content/Context;Z)Z",
        context.object(), jboolean(bind));
}
}

AudioClient::AudioClient()
{
    m_retry.setInterval(200);
    m_timeout.setSingleShot(true);
    connect(&m_retry, &QTimer::timeout, this, [this] {
        if (m_socket.state() == QLocalSocket::UnconnectedState)
            m_socket.connectToServer(socketPath());
    });
    connect(&m_timeout, &QTimer::timeout, this, [this] { fail(tr("Audio did not respond in time.")); });
    connect(&m_socket, &QLocalSocket::connected, this, &AudioClient::send);
    connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
        if (m_pending && !m_retry.isActive())
            fail(tr("Audio process disconnected."));
    });
    connect(&m_socket, &QLocalSocket::readyRead, this, [this] {
        if (!m_socket.canReadLine())
            return;
        const auto reply = QJsonDocument::fromJson(m_socket.readLine()).object();
        if (!reply.value("result").isObject()) {
            fail(tr("Invalid reply from audio process."));
            return;
        }
        finish(ToolResult::text(reply.value("result").toObject(), reply.value("error").toBool()));
    });
}

AudioClient::~AudioClient()
{
    if (m_pending)
        fail(tr("Audio request cancelled."));
    bindService(false);
}

QFuture<ToolResult> AudioClient::call(const QString &operation, const QJsonObject &args)
{
    if (m_pending)
        return QtFuture::makeReadyValueFuture(ToolResult::text({{"error", "Audio is busy."}}, true));

    m_pending = std::make_unique<QPromise<ToolResult>>();
    m_pending->start();
    auto future = m_pending->future();
    m_request = QJsonDocument(QJsonObject{{"operation", operation}, {"arguments", args}})
                    .toJson(QJsonDocument::Compact) + '\n';
    m_timeout.start(12000);
    if (m_socket.state() == QLocalSocket::ConnectedState) {
        send();
    } else if (bindService(true)) {
        m_retry.start();
        m_socket.connectToServer(socketPath());
    } else {
        fail(tr("Could not start the audio process."));
    }
    return future;
}

void AudioClient::send()
{
    m_retry.stop();
    if (m_socket.write(m_request) < 0)
        fail(tr("Could not contact the audio process."));
    m_request.clear();
}

void AudioClient::finish(ToolResult reply)
{
    if (!m_pending)
        return;
    m_retry.stop();
    m_timeout.stop();
    m_request.clear();
    auto pending = std::move(m_pending);
    pending->addResult(std::move(reply));
    pending->finish();
}

void AudioClient::fail(const QString &message)
{
    finish(ToolResult::text({{"error", message}}, true));
    m_socket.abort();
    bindService(false);
}

int runAudioProcess(int argc, char **argv)
{
    QAndroidService app(argc, argv);
    app.setApplicationName(QStringLiteral("Phone MCP"));
    QLocalServer server;
    AudioService audio;
    QObject::connect(&server, &QLocalServer::newConnection, &app, [&] {
        while (auto *socket = server.nextPendingConnection()) {
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket, &audio] {
                while (socket->canReadLine()) {
                    const auto request = QJsonDocument::fromJson(socket->readLine()).object();
                    const auto operation = request.value("operation").toString();
                    const auto args = request.value("arguments").toObject();
                    QJsonObject result;
                    bool error = false;
                    if (operation == "play") {
                        result = audio.play(args.value("format").toString(), args.value("data").toString());
                        error = result.contains("error");
                    } else if (operation == "stop") {
                        result = audio.stop();
                    } else if (operation == "status") {
                        result = audio.status();
                    } else {
                        result = {{"error", "Unknown audio operation."}};
                        error = true;
                    }
                    socket->write(QJsonDocument(QJsonObject{{"result", result}, {"error", error}})
                                      .toJson(QJsonDocument::Compact) + '\n');
                }
            });
        }
    });
    const auto path = socketPath();
    QLocalServer::removeServer(path);
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(path))
        return 1;
    return app.exec();
}
