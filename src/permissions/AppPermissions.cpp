#include "AppPermissions.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QTimer>
#ifdef Q_OS_ANDROID
#include <QJniObject>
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
    // A headless Android service checks permissions on demand, never opens dialogs.
    if (!qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return;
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
    const auto context = QNativeInterface::QAndroidApplication::context();
    const auto permission = QJniObject::fromString(QStringLiteral("android.permission.") + key);
    return context.isValid() && context.callMethod<jint>(
        "checkSelfPermission", permission.object<jstring>()) == 0;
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
    int count = 0;
    for (const auto &entry : entries)
        count += entry.toMap().value("granted").toBool();
    bool pending = false;
#ifdef Q_OS_ANDROID
    const auto activity = QNativeInterface::QAndroidApplication::context();
    pending = activity.isValid() && activity.callMethod<jboolean>("permissionRequestPending");
#endif
    if (m_requesting && !pending && count < entries.size())
        m_feedback = tr("仍有未授权项。若系统不再弹窗，请在系统设置中授权。");
    if (count == entries.size())
        m_feedback.clear();
    if (entries == m_entries && pending == m_requesting)
        return;
    m_grantedCount = count;
    m_requesting = pending;
    m_entries = entries;
    emit changed();
}

void AppPermissions::requestKeys(const QStringList &keys)
{
#ifdef Q_OS_ANDROID
    if (keys.isEmpty() || m_requesting)
        return;
    const auto activity = QNativeInterface::QAndroidApplication::context();
    const auto names = QJniObject::fromString(keys.join(','));
    m_requesting = activity.isValid() && activity.callMethod<jboolean>(
        "requestMissing", names.object<jstring>());
    m_feedback = m_requesting ? QString{} : tr("无法打开系统授权弹窗。");
    emit changed();
#else
    Q_UNUSED(keys);
#endif
}

void AppPermissions::request(const QString &key)
{
    for (const auto &permission : permissions) {
        if (key == QLatin1String(permission.key) && !granted(key)) {
            requestKeys({key});
            return;
        }
    }
}

void AppPermissions::requestAllMissing()
{
    QStringList missing;
    for (const auto &permission : permissions) {
        const auto key = QString::fromLatin1(permission.key);
        if (!granted(key))
            missing.append(key);
    }
    requestKeys(missing);
}
