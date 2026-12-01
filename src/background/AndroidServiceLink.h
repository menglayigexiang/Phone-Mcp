#pragma once

#include "camera/CameraService.h"

#include <QElapsedTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QTimer>

/// Private app-sandbox channel between the window and the independently hosted listener.
/// The service owns the port; the window only controls Android and mirrors a status snapshot.
class AndroidServiceLink : public QObject
{
    Q_OBJECT
public:
    explicit AndroidServiceLink(QObject *parent = nullptr);
    /// Attach the UI on resume and detach on hide. Auto-start exactly once on first activation.
    void attachWindow(CameraService &camera);
    void start();
    void stop();
    bool running() const { return m_running; }
    bool starting() const { return m_launch.isValid(); }
    QStringList addresses() const { return m_addresses; }
    QString error() const { return m_error; }
    /// Service-process API: listen for UI clients and publish the actual HTTP bind result.
    bool host();
    void publish(bool listening, const QStringList &addresses, const QString &error);
    bool hasVisibleWindow() const;
    QFuture<CameraService::Result> capture(const QString &facing);
    void cancelCapture();

signals:
    void changed();

private:
    void reconnect();
    void readSnapshot();
    void readCameraReply(QLocalSocket *peer);
    void finishCapture(CameraService::Result result);
    QByteArray snapshot() const;
    void update(bool running, const QStringList &addresses, const QString &error);
    static bool setAndroidRunning(bool running);
    QLocalServer m_host;
    QLocalSocket m_client;
    QTimer m_retry;
    QTimer m_captureTimeout;
    std::unique_ptr<QPromise<CameraService::Result>> m_capture;
    QPointer<QLocalSocket> m_capturePeer;
    quint64 m_captureSequence = 0;
    CameraService *m_windowCamera = nullptr;
    QElapsedTimer m_launch;
    QString m_path;
    bool m_running = false;
    QStringList m_addresses;
    QString m_error;
};
