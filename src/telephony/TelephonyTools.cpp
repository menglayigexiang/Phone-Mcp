#include "TelephonyTools.h"
#include "background/AndroidTools.h"

#include <QObject>

ToolList telephonyTools(bool executable)
{
    Tool numbers{toolDefinition("phone_numbers_get", "Read the number reported by Android for each active SIM or eSIM. A number can be null."),
                 QObject::tr("获取本机号码"), "READ_PHONE_NUMBERS", QObject::tr("本机号码")};
    numbers.additionalPermissions.append({"READ_PHONE_STATE", QObject::tr("电话状态")});
    Tool sims{toolDefinition("sim_list", "List active subscriptions and default voice, SMS and data subscriptions."),
              QObject::tr("获取 SIM 信息"), "READ_PHONE_STATE", QObject::tr("电话状态")};
#ifdef Q_OS_ANDROID
    if (executable) {
        using namespace AndroidTools;
        const auto pool = worker(2);
        constexpr auto bridge = "com/phonemcp/app/telephony/TelephonyBridge";
        AndroidTools::bindWorker(numbers, pool, [bridge](const QJsonObject &args) {
            return args.isEmpty() ? call(bridge, "numbers") : ToolResult::invalid("Expected no arguments");
        });
        AndroidTools::bindWorker(sims, pool, [bridge](const QJsonObject &args) {
            return args.isEmpty() ? call(bridge, "list") : ToolResult::invalid("Expected no arguments");
        });
    }
#else
    Q_UNUSED(executable);
#endif
    numbers.requiredCapability = "telephony";
    sims.requiredCapability = "telephony";
    return {numbers, sims};
}
