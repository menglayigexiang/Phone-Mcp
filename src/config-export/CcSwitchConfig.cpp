#include "CcSwitchConfig.h"

#include <QJsonDocument>
#include <QJsonObject>

QString CcSwitchConfig::toJson(const QString &address, const QString &serverKey)
{
    const QJsonObject server{
        {"type", "http"},
        {"url", address},
        {"headers", QJsonObject{{"Authorization", QStringLiteral("Bearer <在电脑上填写令牌>")}}}
    };
    const QJsonObject servers{{serverKey, server}};
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"mcpServers", servers}}).toJson());
}
