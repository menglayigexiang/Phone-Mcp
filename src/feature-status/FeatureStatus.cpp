#include "FeatureStatus.h"

#include "McpServer.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"

FeatureStatus::FeatureStatus(McpServer &server, AppPermissions &permissions, InteractionHistory &history)
    : m_server(server), m_permissions(permissions), m_history(history)
{
    connect(&server, &McpServer::stateChanged, this, &FeatureStatus::changed);
    connect(&permissions, &AppPermissions::changed, this, &FeatureStatus::changed);
    connect(&history, &QAbstractItemModel::modelReset, this, &FeatureStatus::changed);
    connect(&history, &QAbstractItemModel::rowsInserted, this, &FeatureStatus::changed);
    connect(&history, &QAbstractItemModel::rowsRemoved, this, &FeatureStatus::changed);
}

QString FeatureStatus::serviceStatus() const
{
    if (m_server.running())
        return tr("MCP 服务运行中");
    if (m_server.starting())
        return tr("正在检查服务…");
    return tr("MCP 服务未启动");
}

QVariantList FeatureStatus::entries() const
{
    const struct {
        const char *tool;
        QString title;
    } features[] = {
        {"ping", tr("连接检测")},
        {"camera_capture", tr("拍照")},
        {"audio_play", tr("音频播放")},
        {"sms_list", tr("读取短信")},
        {"sms_send", tr("发送短信")},
    };
    QVariantList rows;
    for (const auto &feature : features) {
        const auto tool = QString::fromLatin1(feature.tool);
        const auto missing = m_permissions.missingPermission(tool);
        QString status;
        QString reason;
#ifndef Q_OS_ANDROID
        if (tool != "ping") {
            status = tr("不支持");
            reason = tr("此功能需要 Android 手机");
        } else
#endif
        if (!m_server.running()) {
            status = m_server.starting() ? tr("正在检查") : tr("服务未启动");
        } else if (!missing.isEmpty()) {
            status = tr("未授权");
            reason = missing;
        } else {
            reason = m_history.latestToolFailure(tool);
            status = reason.isEmpty() ? tr("可调用") : tr("最近调用失败");
        }
        rows.append(QVariantMap{{"title", feature.title}, {"status", status}, {"reason", reason},
                                {"needsPermission", status == tr("未授权")}});
    }
    return rows;
}
