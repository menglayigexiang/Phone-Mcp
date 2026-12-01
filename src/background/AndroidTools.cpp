#include "AndroidTools.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QPromise>

namespace AndroidTools {

QJniObject context()
{
    return QNativeInterface::QAndroidApplication::context();
}

ToolResult json(const QJniObject &reply)
{
    const auto parsed = QJsonDocument::fromJson(reply.toString().toUtf8());
    if (!parsed.isObject())
        return error("Android did not return a valid result.");
    const auto object = parsed.object();
    return ToolResult::text(object, object.contains("error"));
}

ToolResult call(const char *className, const char *method)
{
    return json(QJniObject::callStaticObjectMethod(className, method,
        "(Landroid/content/Context;)Ljava/lang/String;", context().object()));
}

ToolResult media(const QJniObject &reply, const QString &session, const QString &name,
                 const QString &mimeType)
{
    const auto result = QJsonDocument::fromJson(reply.toString().toUtf8()).object();
    if (result.contains("error"))
        return ToolResult::text(result, true);
    const auto blob = result.value("blob").toString();
    if (blob.isEmpty())
        return error("Android did not return a recording.");
    auto metadata = result;
    metadata.remove("blob");
    auto response = ToolResult::text(metadata, false);
    auto content = response.payload.value("content").toArray();
    content.append(QJsonObject{{"type", "resource"}, {"resource", QJsonObject{
        {"uri", QStringLiteral("phonemcp://recordings/%1/%2").arg(session, name)},
        {"mimeType", mimeType}, {"blob", blob}}}});
    response.payload.insert("content", content);
    return response;
}

bool integer(const QJsonValue &value, int minimum, int maximum)
{
    const auto number = value.toInt(minimum - 1);
    return value.isDouble() && number >= minimum && number <= maximum;
}

Worker worker(int concurrency)
{
    auto pool = std::make_shared<QThreadPool>();
    pool->setMaxThreadCount(concurrency);
    return pool;
}

void bindWorker(Tool &tool, const Worker &pool, Handler handler)
{
    tool.run = [pool, handler = std::move(handler)](const QJsonObject &args) {
        auto promise = std::make_shared<QPromise<ToolResult>>();
        promise->start();
        auto future = promise->future();
        if (!pool->tryStart([promise, handler, args] {
            try {
                promise->addResult(handler(args));
            } catch (...) {
                promise->setException(std::current_exception());
            }
            promise->finish();
        })) {
            promise->addResult(error("This phone capability is busy. Try again."));
            promise->finish();
        }
        return future;
    };
}

}
