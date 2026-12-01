#include "LocationTools.h"
#include "background/AndroidTools.h"

#include <QObject>

ToolList locationTools(bool executable)
{
    Tool location{toolDefinition("location_get", "Request a single fresh phone location. Returns coordinates, accuracy and fix time."),
                  QObject::tr("获取位置"), "ACCESS_COARSE_LOCATION", QObject::tr("大致位置")};
    location.optionalPermissions.append({"ACCESS_FINE_LOCATION", QObject::tr("精确位置")});
#ifdef Q_OS_ANDROID
    if (executable) {
        const auto pool = AndroidTools::worker(1);
        AndroidTools::bindWorker(location, pool, [](const QJsonObject &args) {
            if (!args.isEmpty())
                return ToolResult::invalid("Expected no arguments");
            return AndroidTools::call("com/phonemcp/app/location/LocationBridge", "get");
        });
    }
#else
    Q_UNUSED(executable);
#endif
    location.requiredCapability = "location";
    return {location};
}
