#include "CameraService.h"

#include <QBuffer>
#include <QCameraDevice>
#include <QCoreApplication>
#include <QImage>
#include <QMediaDevices>
#include <QPermissions>

#include <algorithm>
#include <utility>

CameraService::CameraService()
{
    m_session.setCamera(&m_camera);
    m_session.setImageCapture(&m_capture);
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        finish({{}, "Camera capture timed out."});
    });
    connect(&m_capture, &QImageCapture::readyForCaptureChanged, this, [this](bool ready) {
        if (ready)
            captureWhenReady();
    }, Qt::QueuedConnection);
    connect(&m_capture, &QImageCapture::imageCaptured, this, [this](int id, const QImage &image) {
        if (!m_pending || id != m_captureId || id < 0)
            return;
        QByteArray jpeg;
        QBuffer buffer(&jpeg);
        buffer.open(QIODevice::WriteOnly);
        if (image.save(&buffer, "JPEG", 85))
            finish({std::move(jpeg), {}});
        else
            finish({{}, "Could not encode the photo as JPEG."});
    }, Qt::QueuedConnection);
    connect(&m_capture, &QImageCapture::errorOccurred, this,
            [this](int id, QImageCapture::Error, const QString &error) {
        if (m_pending && id == m_captureId)
            finish({{}, error});
    }, Qt::QueuedConnection);
    connect(&m_camera, &QCamera::errorOccurred, this, [this](QCamera::Error, const QString &error) {
        if (m_pending && m_camera.error() != QCamera::NoError)
            finish({{}, error});
    }, Qt::QueuedConnection);
}

CameraService::~CameraService()
{
    cancel();
}

QFuture<CameraService::Result> CameraService::capture(const QString &facing)
{
    if (m_pending)
        return QtFuture::makeReadyValueFuture(Result{{}, "A camera request is already in progress."});

    if (qApp->checkPermission(QCameraPermission{}) != Qt::PermissionStatus::Granted)
        return QtFuture::makeReadyValueFuture(Result{{}, "Camera permission was not granted."});

    auto promise = std::make_shared<QPromise<Result>>();
    promise->start();
    auto future = promise->future();
    m_pending = promise;
    m_timeout.start(25000);
    startCamera(facing);
    return future;
}

void CameraService::startCamera(const QString &facing)
{
    const auto position = facing == "front" ? QCameraDevice::FrontFace : QCameraDevice::BackFace;
    const auto devices = QMediaDevices::videoInputs();
    const auto device = std::find_if(devices.cbegin(), devices.cend(), [position](const QCameraDevice &camera) {
        return camera.position() == position;
    });
    if (device == devices.cend()) {
        finish({{}, "The requested camera is unavailable."});
        return;
    }
    m_camera.setCameraDevice(*device);
    m_camera.start();
    captureWhenReady();
}

void CameraService::captureWhenReady()
{
    if (!m_pending || m_captureId >= 0 || !m_capture.isReadyForCapture())
        return;
    m_captureId = m_capture.capture();
    if (m_captureId < 0)
        finish({{}, "Could not start photo capture."});
}

void CameraService::cancel()
{
    if (m_pending)
        finish({{}, "Camera capture cancelled."});
}

void CameraService::finish(Result result)
{
    auto promise = std::move(m_pending);
    m_timeout.stop();
    m_captureId = -1;
    m_camera.stop();
    promise->addResult(std::move(result));
    promise->finish();
}
