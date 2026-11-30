#include "AppPermissions.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QTimer>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QPermissions>
#endif

namespace {
struct Permission {
    const char *key;
    const char *label;
    const char *tool;
    const char *feature;
};
constexpr Permission permissions[] = {
    {"CAMERA", QT_TRANSLATE_NOOP("AppPermissions", "相机"), "camera_capture", QT_TRANSLATE_NOOP("AppPermissions", "拍照")},
    {"READ_SMS", QT_TRANSLATE_NOOP("AppPermissions", "读取短信"), "sms_list", QT_TRANSLATE_NOOP("AppPermissions", "读取短信")},
    {"SEND_SMS", QT_TRANSLATE_NOOP("AppPermissions", "发送短信"), "sms_send", QT_TRANSLATE_NOOP("AppPermissions", "发送短信")}
};
}

AppPermissions::AppPermissions(QObject *parent) : QObject(parent)
{
#ifdef Q_OS_ANDROID
    auto *timer = new QTimer(this);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, &AppPermissions::refresh);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            [this, timer](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            refresh();
            timer->start();
        } else {
            timer->stop();
        }
    });
    if (qGuiApp->applicationState() == Qt::ApplicationActive)
        timer->start();
    refresh();
#endif
}

bool AppPermissions::granted(const QString &key) const
{
#ifdef Q_OS_ANDROID
    if (key == "CAMERA")
        return qApp->checkPermission(QCameraPermission{}) == Qt::PermissionStatus::Granted;
    const auto context = QNativeInterface::QAndroidApplication::context();
    const auto permission = QJniObject::fromString(QStringLiteral("android.permission.") + key);
    return context.isValid() && context.callMethod<jint>(
        "checkSelfPermission", "(Ljava/lang/String;)I", permission.object()) == 0;
#else
    Q_UNUSED(key);
    return false;
#endif
}

QString AppPermissions::missingPermission(const QString &tool) const
{
#ifdef Q_OS_ANDROID
    for (const auto &permission : permissions) {
        if (tool == QLatin1String(permission.tool) && !granted(QLatin1String(permission.key)))
            return tr("缺少%1权限").arg(tr(permission.label));
    }
#else
    Q_UNUSED(tool);
#endif
    return {};
}

void AppPermissions::refresh()
{
    QVariantList entries;
    for (const auto &permission : permissions) {
        entries.append(QVariantMap{{"key", QString::fromLatin1(permission.key)},
                                  {"label", tr(permission.label)},
                                  {"feature", tr(permission.feature)},
                                  {"granted", granted(QLatin1String(permission.key))}});
    }
    if (entries == m_entries)
        return;
    m_entries = std::move(entries);
    emit changed();
}

void AppPermissions::request(const QString &key)
{
#ifdef Q_OS_ANDROID
    if (key == "CAMERA") {
        qApp->requestPermission(QCameraPermission{}, this, [this](const QPermission &) { refresh(); });
    } else if (key == "READ_SMS" || key == "SEND_SMS") {
        const auto activity = QNativeInterface::QAndroidApplication::context();
        const auto permission = QJniObject::fromString(QStringLiteral("android.permission.") + key);
        if (activity.isValid())
            QJniObject::callStaticMethod<void>("com/phonemcp/app/SmsBridge", "requestPermission",
                "(Landroid/app/Activity;Ljava/lang/String;)V", activity.object(), permission.object());
    }
#else
    Q_UNUSED(key);
#endif
}
