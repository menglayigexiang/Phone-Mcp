#include "AndroidServiceLink.h"

#include <QDir>
#include <QGuiApplication>
#include <QJniObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>


AndroidServiceLink::AndroidServiceLink(QObject *parent) : QObject(parent)
{
    const QDir directory(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    directory.mkpath(".");
    m_path = directory.filePath("mcp-control.sock");
    m_retry.setInterval(750);
    connect(&m_retry, &QTimer::timeout, this, &AndroidServiceLink::reconnect);
    connect(&m_client, &QLocalSocket::readyRead, this, &AndroidServiceLink::readSnapshot);
    connect(&m_client, &QLocalSocket::disconnected, this, [this] {
        ++m_connection;
        emit windowDisconnected();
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

void AndroidServiceLink::attachWindow()
{
    const auto onState = [this, first = true](Qt::ApplicationState state) mutable {
        if (state != Qt::ApplicationActive) {
            m_retry.stop();
            m_client.abort();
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
        if (!state.contains("running")) {
            if (QGuiApplication::applicationState() == Qt::ApplicationActive)
                emit windowMessage(state, m_connection);
            continue;
        }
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
            connect(peer, &QLocalSocket::disconnected, this, [this, peer] { emit peerDisconnected(peer); });
            connect(peer, &QLocalSocket::readyRead, this, [this, peer] {
                while (peer->canReadLine())
                    emit peerMessage(peer, QJsonDocument::fromJson(peer->readLine()).object());
            });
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

QList<QLocalSocket *> AndroidServiceLink::peers() const
{
    return m_host.findChildren<QLocalSocket *>();
}

bool AndroidServiceLink::send(QLocalSocket *peer, const QJsonObject &message)
{
    return peer->write(QJsonDocument(message).toJson(QJsonDocument::Compact) + '\n') >= 0;
}

void AndroidServiceLink::reply(quint64 connection, const QJsonObject &message)
{
    if (connection == m_connection && m_client.state() == QLocalSocket::ConnectedState)
        send(&m_client, message);
}

void AndroidServiceLink::publish(bool listening, const QStringList &addresses, const QString &error)
{
    update(listening, addresses, error);
    for (auto *peer : m_host.findChildren<QLocalSocket *>()) peer->write(snapshot());
}
