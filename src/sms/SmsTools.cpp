#include "SmsTools.h"
#include "SmsService.h"

#include <QObject>
#include <QPromise>
#include <QThreadPool>

#include <memory>

ToolList smsTools(bool executable)
{
    Tool list{QJsonObject{
                {"name", "sms_list"}, {"description", "Read incoming SMS from the Android inbox."},
                {"inputSchema", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"sender", QJsonObject{{"type", "string"}, {"description", "Exact sender match"}}},
                        {"from", QJsonObject{{"type", "string"}, {"format", "date-time"}}},
                        {"to", QJsonObject{{"type", "string"}, {"format", "date-time"}}},
                        {"limit", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 100}, {"default", 20}}}}},
                    {"additionalProperties", false}}}}, QObject::tr("读取短信"), "READ_SMS", QObject::tr("读取短信")};
    Tool send{QJsonObject{
                {"name", "sms_send"}, {"description", "Send an SMS and wait for Android's send result."},
                {"inputSchema", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"recipient", QJsonObject{{"type", "string"}}},
                        {"body", QJsonObject{{"type", "string"}}}}},
                    {"required", QJsonArray{"recipient", "body"}},
                    {"additionalProperties", false}}}}, QObject::tr("发送短信"), "SEND_SMS", QObject::tr("发送短信")};

#ifdef Q_OS_ANDROID
    if (executable) {
        // A blocked provider or send operation cannot consume another feature's worker.
        static QThreadPool workers;
        workers.setMaxThreadCount(2);
        const auto bind = [](QJsonObject (*execute)(const QJsonObject &)) {
            return [execute](const QJsonObject &args) {
                auto result = std::make_shared<QPromise<ToolResult>>();
                result->start();
                auto future = result->future();
                if (!workers.tryStart([result, execute, args] {
                    try {
                        const auto reply = execute(args);
                        result->addResult(ToolResult::text(reply, reply.value("status") != "success"));
                    } catch (...) {
                        result->setException(std::current_exception());
                    }
                    result->finish();
                })) {
                    result->addResult(ToolResult::text({{"error", "SMS is busy."}}, true));
                    result->finish();
                }
                return future;
            };
        };
        list.run = bind(SmsService::list);
        send.run = bind(SmsService::send);
    }
#else
    Q_UNUSED(executable);
#endif
    list.requiredCapability = "telephony";
    send.requiredCapability = "telephony";
    return {list, send};
}
