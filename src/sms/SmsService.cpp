#include "SmsService.h"

#include <QDateTime>
#include <QJsonDocument>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QCoreApplication>
#endif

namespace {
QJsonObject error(const QString &message)
{
    return {{"status", "failed"}, {"error", message}};
}

QJsonObject callAndroid(const char *method, const QJsonObject &arguments)
{
#ifdef Q_OS_ANDROID
    auto activity = QNativeInterface::QAndroidApplication::context();
    auto json = QJniObject::fromString(QString::fromUtf8(QJsonDocument(arguments).toJson(QJsonDocument::Compact)));
    auto result = QJniObject::callStaticObjectMethod(
        "com/phonemcp/app/SmsBridge", method,
        "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
        activity.object(), json.object());
    if (result.isValid())
        return QJsonDocument::fromJson(result.toString().toUtf8()).object();
#endif
    return error(QStringLiteral("SMS operation unavailable"));
}
}

QJsonObject SmsService::list(const QJsonObject &arguments)
{
    const auto limitValue = arguments.value("limit");
    const int limit = limitValue.isUndefined() ? 20 : limitValue.toInt(-1);
    if (limit < 1 || limit > 100)
        return error(QStringLiteral("limit must be an integer from 1 to 100"));

    QJsonObject filters{{"limit", limit}};
    const auto sender = arguments.value("sender");
    if (!sender.isUndefined()) {
        if (!sender.isString() || sender.toString().trimmed().isEmpty())
            return error(QStringLiteral("sender must be a nonempty string"));
        filters.insert("sender", sender);
    }

    for (const auto *key : {"from", "to"}) {
        const auto value = arguments.value(key);
        if (value.isUndefined())
            continue;
        const auto date = QDateTime::fromString(value.toString(), Qt::ISODate);
        if (!date.isValid() || date.timeSpec() == Qt::LocalTime)
            return error(QStringLiteral("from and to require ISO 8601 timestamps with an offset"));
        filters.insert(key, date.toMSecsSinceEpoch());
    }
    if (filters.contains("from") && filters.contains("to")
        && filters.value("from").toDouble() > filters.value("to").toDouble())
        return error(QStringLiteral("from must be earlier than or equal to to"));
    return callAndroid("list", filters);
}

QJsonObject SmsService::send(const QJsonObject &arguments)
{
    const auto recipient = arguments.value("recipient").toString().trimmed();
    const auto body = arguments.value("body").toString();
    if (recipient.isEmpty() || body.trimmed().isEmpty())
        return error(QStringLiteral("recipient and body must be nonempty strings"));
    return callAndroid("send", {{"recipient", recipient}, {"body", body}});
}

void SmsService::requestPermissions()
{
#ifdef Q_OS_ANDROID
    auto activity = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>("com/phonemcp/app/SmsBridge", "requestPermissions",
                                       "(Landroid/app/Activity;)V", activity.object());
#endif
}
