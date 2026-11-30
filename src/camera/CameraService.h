#pragma once

#include <QCamera>
#include <QFuture>
#include <QImageCapture>
#include <QMediaCaptureSession>
#include <QPromise>
#include <QTimer>

#include <memory>

class CameraService : public QObject
{
public:
    struct Result {
        QByteArray jpeg;
        QString error;
    };

    CameraService();
    ~CameraService() override;
    QFuture<Result> capture(const QString &facing);
    void cancel();

private:
    void startCamera(const QString &facing);
    void captureWhenReady();
    void finish(Result result);

    QCamera m_camera;
    QImageCapture m_capture;
    QMediaCaptureSession m_session;
    QTimer m_timeout;
    std::shared_ptr<QPromise<Result>> m_pending;
    int m_captureId = -1;
};
