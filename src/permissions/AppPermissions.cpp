#include "AppPermissions.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QTimer>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QOperatingSystemVersion>
#endif

AppPermissions::AppPermissions(const ToolList &tools, QObject *parent)
    : QObject(parent)
{
    for (const auto &tool : tools) {
        const auto add = [this, &tool](const QString &key, const QString &label) {
            if (key.isEmpty() || m_permissionKeys.contains(key))
                return;
            m_permissions.append({key, label, tool.title});
            m_permissionKeys.insert(key);
        };
        add(tool.permission, tool.permissionLabel);
        for (const auto &[key, label] : tool.additionalPermissions)
            add(key, label);
        for (const auto &[key, label] : tool.optionalPermissions)
            add(key, label);
    }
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
    if (key == "ACTIVITY_RECOGNITION"
        && QOperatingSystemVersion::current() < QOperatingSystemVersion::Android10)
        return true;
    const auto context = QNativeInterface::QAndroidApplication::context();
    const auto permission = QJniObject::fromString(QStringLiteral("android.permission.") + key);
    return context.isValid() && context.callMethod<jint>(
        "checkSelfPermission", permission.object<jstring>()) == 0;
#else
    Q_UNUSED(key);
    return false;
#endif
}

QString AppPermissions::missingPermission(const Tool &tool) const
{
#ifdef Q_OS_ANDROID
    if (!tool.permission.isEmpty() && !granted(tool.permission))
        return tr("缺少%1权限").arg(tool.permissionLabel);
    for (const auto &[key, label] : tool.additionalPermissions) {
        if (!granted(key))
            return tr("缺少%1权限").arg(label);
    }
#else
    Q_UNUSED(tool);
#endif
    return {};
}

void AppPermissions::refresh()
{
    QVariantList entries;
    for (const auto &permission : m_permissions) {
        entries.append(QVariantMap{{"key", permission.key},
                                  {"label", permission.label},
                                  {"feature", permission.feature},
                                  {"granted", granted(permission.key)}});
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
    auto requested = keys;
    if (requested.contains("ACCESS_FINE_LOCATION") && !requested.contains("ACCESS_COARSE_LOCATION"))
        requested.prepend("ACCESS_COARSE_LOCATION");
    const auto names = QJniObject::fromString(requested.join(','));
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
    for (const auto &permission : m_permissions) {
        if (key == permission.key && !granted(key)) {
            requestKeys({key});
            return;
        }
    }
}

void AppPermissions::requestAllMissing()
{
    QStringList missing;
    for (const auto &permission : m_permissions) {
        const auto key = permission.key;
        if (!granted(key))
            missing.append(key);
    }
    requestKeys(missing);
}
