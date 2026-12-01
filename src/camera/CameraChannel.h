#pragma once

#include "CameraService.h"

#include <QPointer>
#include <QLocalSocket>

class AndroidServiceLink;

class CameraChannel : public QObject
{
public:
    explicit CameraChannel(AndroidServiceLink &link, CameraService *windowCamera = nullptr);
    QFuture<CameraService::Result> capture(const QString &facing);
    void cancelCapture();

private:
    void readReply(QLocalSocket *peer, const QJsonObject &reply);
    void finishCapture(CameraService::Result result);

    AndroidServiceLink &m_link;
    QTimer m_captureTimeout;
    std::unique_ptr<QPromise<CameraService::Result>> m_capture;
    QPointer<QLocalSocket> m_capturePeer;
    quint64 m_captureSequence = 0;
};
