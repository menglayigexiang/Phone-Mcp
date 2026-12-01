#pragma once

#include <QFuture>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>

#include <functional>

struct ToolResult
{
    QJsonObject payload;
    QString invalidArguments;

    static ToolResult text(const QJsonObject &value, bool error);
    static ToolResult invalid(const QString &message);
};

struct Tool
{
    QJsonObject definition;
    QString title;
    QString permission;
    QString permissionLabel;
    bool androidOnly = true;
    QString windowRequiredMessage;
    std::function<QFuture<ToolResult>(const QJsonObject &)> run;
    std::function<void(QJsonObject &)> summarizeArguments;

    QList<QPair<QString, QString>> additionalPermissions;
    QList<QPair<QString, QString>> optionalPermissions;
    std::function<void(QJsonObject &)> summarizeResult;
    QString requiredCapability;

    QString name() const { return definition.value("name").toString(); }
};

using ToolList = QList<Tool>;

QJsonObject toolDefinition(const QString &name, const QString &description,
                           const QJsonObject &properties = {}, const QJsonArray &required = {});
