#include "CameraChannel.h"

#include "background/AndroidServiceLink.h"

CameraChannel::CameraChannel(AndroidServiceLink &link, CameraService *windowCamera)
    : m_link(link)
{
    m_captureTimeout.setSingleShot(true);
    connect(&m_captureTimeout, &QTimer::timeout, this, [this] {
        finishCapture({{}, tr("Camera did not respond in time.")});
    });
    connect(&link, &AndroidServiceLink::peerMessage, this, &CameraChannel::readReply);
    connect(&link, &AndroidServiceLink::peerDisconnected, this, [this](QLocalSocket *peer) {
        if (m_capturePeer == peer)
            finishCapture({{}, tr("Phone app is no longer available for camera capture.")});
    });
    if (!windowCamera)
        return;
    connect(&link, &AndroidServiceLink::windowDisconnected, windowCamera, &CameraService::cancel);
    connect(&link, &AndroidServiceLink::windowMessage, this,
            [this, windowCamera](const QJsonObject &message, quint64 connection) {
        const auto request = message.value("capture").toString();
        if (request.isEmpty())
            return;
        windowCamera->capture(message.value("facing").toString()).then(
            this, [this, request, connection](const CameraService::Result &result) {
                m_link.reply(connection, {{"capture", request},
                                         {"jpeg", QString::fromLatin1(result.jpeg.toBase64())},
                                         {"error", result.error}});
            });
    });
}

QFuture<CameraService::Result> CameraChannel::capture(const QString &facing)
{
    if (m_capture)
        return QtFuture::makeReadyValueFuture(CameraService::Result{{}, tr("Camera capture is already in progress.")});
    for (auto *peer : m_link.peers()) {
        if (peer->state() != QLocalSocket::ConnectedState)
            continue;
        m_capturePeer = peer;
        m_capture = std::make_unique<QPromise<CameraService::Result>>();
        m_capture->start();
        auto future = m_capture->future();
        const QJsonObject request{{"capture", QString::number(++m_captureSequence)}, {"facing", facing}};
        m_captureTimeout.start(15000);
        if (!m_link.send(peer, request))
            finishCapture({{}, tr("Could not contact the phone camera.")});
        return future;
    }
    return QtFuture::makeReadyValueFuture(CameraService::Result{{}, tr("Open the phone app before taking a photo.")});
}

void CameraChannel::readReply(QLocalSocket *peer, const QJsonObject &reply)
{
    if (!m_capture || peer != m_capturePeer
        || reply.value("capture").toString() != QString::number(m_captureSequence))
        return;
    auto result = CameraService::Result{QByteArray::fromBase64(reply.value("jpeg").toString().toLatin1()),
                                        reply.value("error").toString()};
    if (result.jpeg.isEmpty() && result.error.isEmpty())
        result.error = tr("Camera returned no image.");
    finishCapture(std::move(result));
}

void CameraChannel::cancelCapture()
{
    finishCapture({{}, tr("Camera capture cancelled.")});
}

void CameraChannel::finishCapture(CameraService::Result result)
{
    if (!m_capture)
        return;
    m_captureTimeout.stop();
    m_capturePeer.clear();
    auto promise = std::move(m_capture);
    promise->addResult(std::move(result));
    promise->finish();
}
