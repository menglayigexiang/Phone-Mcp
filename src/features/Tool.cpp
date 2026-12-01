#include "Tool.h"

#include <QJsonDocument>

ToolResult ToolResult::text(const QJsonObject &value, bool error)
{
    const auto json = QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));
    return {{{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", json}}}},
             {"structuredContent", value}, {"isError", error}}, {}};
}

ToolResult ToolResult::invalid(const QString &message)
{
    return {{}, message};
}

QJsonObject toolDefinition(const QString &name, const QString &description,
                           const QJsonObject &properties, const QJsonArray &required)
{
    QJsonObject schema{{"type", "object"}, {"properties", properties}, {"additionalProperties", false}};
    if (!required.isEmpty())
        schema.insert("required", required);
    return {{"name", name}, {"description", description}, {"inputSchema", schema}};
}
