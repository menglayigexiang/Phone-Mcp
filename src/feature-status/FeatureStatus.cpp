#include "FeatureStatus.h"

#include "McpServer.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"

FeatureStatus::FeatureStatus(McpServer &server, AppPermissions &permissions, InteractionHistory &history,
                             const ToolList &tools)
    : m_server(server), m_permissions(permissions), m_history(history), m_tools(tools)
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
    QVariantList rows;
    for (const auto &feature : m_tools) {
        if (feature.title.isEmpty())
            continue;
        const auto missing = m_permissions.missingPermission(feature);
        QString status;
        QString reason;
#ifndef Q_OS_ANDROID
        if (feature.androidOnly) {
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
            reason = m_history.latestToolFailure(feature.name());
            status = reason.isEmpty() ? tr("可调用") : tr("最近调用失败");
        }
        rows.append(QVariantMap{{"title", feature.title}, {"status", status}, {"reason", reason},
                                {"needsPermission", status == tr("未授权")}});
    }
    return rows;
}
