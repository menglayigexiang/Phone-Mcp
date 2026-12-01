#include "AndroidServiceLink.h"

#include <QDir>
#include <QGuiApplication>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QFuture>

AndroidServiceLink::AndroidServiceLink(QObject *parent) : QObject(parent)
{
    const QDir directory(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    directory.mkpath(".");
    m_path = directory.filePath("mcp-control.sock");
    m_retry.setInterval(750);
    m_captureTimeout.setSingleShot(true);
    connect(&m_captureTimeout, &QTimer::timeout, this, [this] {
        finishCapture({{}, tr("Camera did not respond in time.")});
    });
    connect(&m_retry, &QTimer::timeout, this, &AndroidServiceLink::reconnect);
    connect(&m_client, &QLocalSocket::readyRead, this, &AndroidServiceLink::readSnapshot);
    connect(&m_client, &QLocalSocket::disconnected, this, [this] {
        if (m_windowCamera)
            m_windowCamera->cancel();
        if (QGuiApplication::applicationState() == Qt::ApplicationActive)
            update(false, {}, m_error);
    });
}

bool AndroidServiceLink::setAndroidRunning(bool running)
{
    const auto context = QNativeInterface::QAndroidApplication::context();
    return context.isValid() && QJniObject::callStaticMethod<jboolean>(
        "com/phonemcp/app/McpForegroundService", "setRunning", "(Landroid/content/Context;Z)Z",
        context.object(), jboolean(running));
}

void AndroidServiceLink::attachWindow(CameraService &camera)
{
    m_windowCamera = &camera;
    const auto onState = [this, first = true](Qt::ApplicationState state) mutable {
        if (state != Qt::ApplicationActive) {
            m_retry.stop();
            m_client.abort();
            m_windowCamera->cancel();
            return;
        }
        m_retry.start();
        if (first) {
            first = false;
            start();
        } else {
            reconnect();
        }
    };
    // Invoke and subsequently connect the same mutable state (not two independent copies).
    auto handler = onState;
    handler(QGuiApplication::applicationState());
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, std::move(handler));
}

void AndroidServiceLink::start()
{
    if (m_launch.isValid() || running()) return;
    if (!setAndroidRunning(true)) {
        update(false, {}, tr("Android 未允许启动前台服务。"));
        return;
    }
    m_launch.start();
    update(false, {}, tr("正在连接后台服务…"));
    reconnect();
}

void AndroidServiceLink::stop()
{
    if (!setAndroidRunning(false)) {
        update(m_running, m_addresses, tr("无法停止 Android 服务。"));
        return;
    }
    m_launch.invalidate();
    // Keep the last running state until the host actually closes the control socket.
}

void AndroidServiceLink::reconnect()
{
    if (m_launch.isValid() && m_launch.elapsed() > 15000) {
        m_launch.invalidate();
        update(false, {}, tr("后台服务未就绪，请重试。"));
    }
    if (m_client.state() == QLocalSocket::UnconnectedState)
        m_client.connectToServer(m_path);
}

void AndroidServiceLink::readSnapshot()
{
    while (m_client.canReadLine()) {
        const auto state = QJsonDocument::fromJson(m_client.readLine()).object();
        if (state.contains("capture") && m_windowCamera
            && QGuiApplication::applicationState() == Qt::ApplicationActive) {
            const auto request = state.value("capture").toString();
            m_windowCamera->capture(state.value("facing").toString()).then(
                this, [this, request](const CameraService::Result &result) {
                    const QJsonObject reply{{"capture", request},
                                            {"jpeg", QString::fromLatin1(result.jpeg.toBase64())},
                                            {"error", result.error}};
                    m_client.write(QJsonDocument(reply).toJson(QJsonDocument::Compact) + '\n');
                });
            continue;
        }
        if (!state.contains("running")) continue;
        QStringList addresses;
        for (const auto &item : state.value("addresses").toArray()) addresses.append(item.toString());
        m_launch.invalidate();
        update(state.value("running").toBool(), addresses, state.value("error").toString());
    }
}

void AndroidServiceLink::update(bool running, const QStringList &addresses, const QString &error)
{
    if (running == m_running && addresses == m_addresses && error == m_error) return;
    m_running = running;
    m_addresses = addresses;
    m_error = error;
    emit changed();
}

QByteArray AndroidServiceLink::snapshot() const
{
    const QJsonObject data{{"running", m_running}, {"addresses", QJsonArray::fromStringList(m_addresses)},
                           {"error", m_error}};
    return QJsonDocument(data).toJson(QJsonDocument::Compact) + '\n';
}

bool AndroidServiceLink::host()
{
    // Android starts only one instance of this service; an unclean exit may leave a socket inode.
    QLocalServer::removeServer(m_path);
    m_host.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_host, &QLocalServer::newConnection, this, [this] {
        while (auto *peer = m_host.nextPendingConnection()) {
            peer->setParent(&m_host);
            connect(peer, &QLocalSocket::disconnected, peer, &QObject::deleteLater);
            connect(peer, &QLocalSocket::disconnected, this, [this, peer] {
                if (m_capturePeer == peer)
                    finishCapture({{}, tr("Phone app is no longer available for camera capture.")});
            });
            connect(peer, &QLocalSocket::readyRead, this, [this, peer] { readCameraReply(peer); });
            peer->write(snapshot());
        }
    });
    return m_host.listen(m_path);
}

bool AndroidServiceLink::hasVisibleWindow() const
{
    for (auto *peer : m_host.findChildren<QLocalSocket *>())
        if (peer->state() == QLocalSocket::ConnectedState) return true;
    return false;
}

QFuture<CameraService::Result> AndroidServiceLink::capture(const QString &facing)
{
    if (m_capture)
        return QtFuture::makeReadyValueFuture(CameraService::Result{{}, tr("Camera capture is already in progress.")});
    for (auto *peer : m_host.findChildren<QLocalSocket *>()) {
        if (peer->state() != QLocalSocket::ConnectedState)
            continue;
        m_capturePeer = peer;
        m_capture = std::make_unique<QPromise<CameraService::Result>>();
        m_capture->start();
        auto future = m_capture->future();
        const QJsonObject request{{"capture", QString::number(++m_captureSequence)}, {"facing", facing}};
        m_captureTimeout.start(15000);
        if (peer->write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n') < 0)
            finishCapture({{}, tr("Could not contact the phone camera.")});
        return future;
    }
    return QtFuture::makeReadyValueFuture(CameraService::Result{{}, tr("Open the phone app before taking a photo.")});
}

void AndroidServiceLink::readCameraReply(QLocalSocket *peer)
{
    while (peer->canReadLine()) {
        const auto reply = QJsonDocument::fromJson(peer->readLine()).object();
        if (peer != m_capturePeer || reply.value("capture").toString() != QString::number(m_captureSequence))
            continue;
        auto result = CameraService::Result{QByteArray::fromBase64(reply.value("jpeg").toString().toLatin1()),
                                            reply.value("error").toString()};
        if (result.jpeg.isEmpty() && result.error.isEmpty())
            result.error = tr("Camera returned no image.");
        finishCapture(std::move(result));
    }
}

void AndroidServiceLink::cancelCapture()
{
    finishCapture({{}, tr("Camera capture cancelled.")});
}

void AndroidServiceLink::finishCapture(CameraService::Result result)
{
    if (!m_capture)
        return;
    m_captureTimeout.stop();
    m_capturePeer.clear();
    auto promise = std::move(m_capture);
    promise->addResult(std::move(result));
    promise->finish();
}

void AndroidServiceLink::publish(bool listening, const QStringList &addresses, const QString &error)
{
    update(listening, addresses, error);
    for (auto *peer : m_host.findChildren<QLocalSocket *>()) peer->write(snapshot());
}
