#include "CameraService.h"

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QPermissions>

CameraService::CameraService()
{
    m_poll.setInterval(50);
    connect(&m_poll, &QTimer::timeout, this, &CameraService::readCaptureResult);
}

CameraService::~CameraService()
{
    cancel();
}

QFuture<CameraService::Result> CameraService::capture(const QString &facing)
{
    if (m_pending)
        return QtFuture::makeReadyValueFuture(Result{{}, "A camera request is already in progress."});
    if (!QNativeInterface::QAndroidApplication::isActivityContext())
        return QtFuture::makeReadyValueFuture(Result{{}, "Open the phone app before taking a photo."});
    if (qApp->checkPermission(QCameraPermission{}) != Qt::PermissionStatus::Granted)
        return QtFuture::makeReadyValueFuture(Result{{}, "Camera permission was not granted."});

    const auto context = QNativeInterface::QAndroidApplication::context();
    m_capture = QJniObject("com/phonemcp/app/CameraCapture", "(Landroid/content/Context;Z)V",
                           context.object(), jboolean(facing == "front"));
    if (!m_capture.isValid())
        return QtFuture::makeReadyValueFuture(Result{{}, "Could not start the Android camera."});

    m_pending = std::make_unique<QPromise<Result>>();
    m_pending->start();
    m_elapsed.start();
    m_poll.start();
    return m_pending->future();
}

void CameraService::readCaptureResult()
{
    const auto image = m_capture.callObjectMethod("jpeg", "()[B");
    if (image.isValid()) {
        QJniEnvironment env;
        const auto bytes = image.object<jbyteArray>();
        QByteArray jpeg(env->GetArrayLength(bytes), Qt::Uninitialized);
        env->GetByteArrayRegion(bytes, 0, jpeg.size(), reinterpret_cast<jbyte *>(jpeg.data()));
        finish({std::move(jpeg), {}});
        return;
    }
    const auto error = m_capture.callObjectMethod("error", "()Ljava/lang/String;").toString();
    if (!error.isEmpty())
        finish({{}, error});
    else if (m_elapsed.elapsed() >= 12000)
        finish({{}, "Camera capture timed out."});
}

void CameraService::cancel()
{
    if (m_pending)
        finish({{}, "Camera capture cancelled."});
}

void CameraService::finish(Result result)
{
    m_poll.stop();
    m_capture.callMethod<void>("cancel");
    m_capture = {};
    auto promise = std::move(m_pending);
    promise->addResult(std::move(result));
    promise->finish();
}
