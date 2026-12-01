#pragma once

#include <QByteArray>
#include <QFuture>
#include <QJniObject>
#include <QElapsedTimer>
#include <QObject>
#include <QPromise>
#include <QString>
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
    void readCaptureResult();
    void finish(Result result);

    QJniObject m_capture;
    QTimer m_poll;
    QElapsedTimer m_elapsed;
    std::unique_ptr<QPromise<Result>> m_pending;
};
