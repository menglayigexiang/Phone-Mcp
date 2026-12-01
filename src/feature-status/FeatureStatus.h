#pragma once

#include "features/Tool.h"

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

class AppPermissions;
class InteractionHistory;
class McpServer;

class FeatureStatus : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString serviceStatus READ serviceStatus NOTIFY changed)

public:
    FeatureStatus(McpServer &server, AppPermissions &permissions, InteractionHistory &history,
                  const ToolList &tools);
    QVariantList entries() const;
    QString serviceStatus() const;

signals:
    void changed();

private:
    McpServer &m_server;
    AppPermissions &m_permissions;
    InteractionHistory &m_history;
    const ToolList &m_tools;
};
