#pragma once

#include "features/Tool.h"

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QThreadPool>
#include <memory>

namespace AndroidTools {

QJniObject context();

inline ToolResult error(const QString &message)
{
    return ToolResult::text({{"error", message}}, true);
}

ToolResult json(const QJniObject &reply);
ToolResult call(const char *className, const char *method);
ToolResult media(const QJniObject &reply, const QString &session, const QString &name,
                 const QString &mimeType);
bool integer(const QJsonValue &value, int minimum, int maximum);

using Worker = std::shared_ptr<QThreadPool>;
Worker worker(int concurrency);

using Handler = std::function<ToolResult(const QJsonObject &)>;
void bindWorker(Tool &tool, const Worker &pool, Handler handler);

void bindIdQuery(Tool &tool, const Worker &pool, const char *className,
                 const char *method, const QString &idField);

}
#endif
