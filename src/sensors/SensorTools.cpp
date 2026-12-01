#include "SensorTools.h"
#include "background/AndroidTools.h"

#include <QObject>
#include <climits>
#ifdef Q_OS_ANDROID
#include <QOperatingSystemVersion>
#endif

ToolList sensorTools(bool executable)
{
    const QJsonObject id{{"type", "integer"}, {"minimum", 1}};
    const QJsonObject duration{{"type", "integer"}, {"minimum", 50}, {"maximum", 10000}};
    Tool list{toolDefinition("sensors_list", "List the phone's available Android sensors and their IDs."),
              QObject::tr("传感器清单")};
    Tool sample{toolDefinition("sensors_sample", "Sample one or more sensors by ID for a bounded time.", {
        {"sensor_ids", QJsonObject{{"type", "array"}, {"items", id}, {"minItems", 1}, {"maxItems", 16},
                                   {"uniqueItems", true}}},
        {"duration_ms", duration},
        {"interval_ms", QJsonObject{{"type", "integer"}, {"minimum", 20}, {"maximum", 1000}, {"default", 100}}}
    }, {"sensor_ids", "duration_ms"}), QObject::tr("传感器采样")};
    sample.optionalPermissions.append({"ACTIVITY_RECOGNITION", QObject::tr("活动识别")});
    sample.summarizeResult = [](QJsonObject &result) {
        auto data = result.value("structuredContent").toObject();
        if (!data.contains("sensors"))
            return;
        QJsonArray rows;
        for (const auto &value : data.value("sensors").toArray()) {
            auto sensor = value.toObject();
            if (sensor.contains("events"))
                sensor.insert("event_count", sensor.take("events").toArray().size());
            rows.append(sensor);
        }
        data.insert("sensors", rows);
        result = ToolResult::text(data, false).payload;
    };
    Tool wait{toolDefinition("sensors_wait_event", "Wait for the next Android event from a sensor ID.", {
        {"sensor_id", id}, {"timeout_ms", QJsonObject{{"type", "integer"}, {"minimum", 50}, {"maximum", 20000}}}
    }, {"sensor_id", "timeout_ms"}), QObject::tr("等待传感器事件")};
    Tool orientation{toolDefinition("device_orientation_get", "Read heading relative to magnetic north, pitch and roll in degrees."),
                     QObject::tr("设备姿态")};
#ifdef Q_OS_ANDROID
    const auto version = QOperatingSystemVersion::current();
    sample.optionalPermissions.append({
        version.majorVersion() >= 16 ? "health.READ_HEART_RATE" : "BODY_SENSORS",
        QObject::tr("身体传感器")
    });
    if (executable) {
        using namespace AndroidTools;
        const auto pool = worker(4);
        const auto discovery = worker(1);
        constexpr auto bridge = "com/phonemcp/app/sensors/SensorBridge";
        AndroidTools::bindWorker(list, discovery, [bridge](const QJsonObject &args) {
            return args.isEmpty() ? call(bridge, "list") : ToolResult::invalid("Expected no arguments");
        });
        AndroidTools::bindWorker(orientation, pool, [bridge](const QJsonObject &args) {
            return args.isEmpty() ? call(bridge, "orientation") : ToolResult::invalid("Expected no arguments");
        });
        AndroidTools::bindWorker(sample, pool, [bridge](const QJsonObject &args) {
            const auto ids = args.value("sensor_ids").toArray();
            const auto duration = args.value("duration_ms");
            const auto interval = args.value("interval_ms");
            if (args.size() != (interval.isUndefined() ? 2 : 3) || ids.isEmpty() || ids.size() > 16
                || !integer(duration, 50, 10000) || (!interval.isUndefined() && !integer(interval, 20, 1000)))
                return ToolResult::invalid("Expected sensor_ids, duration_ms and optional interval_ms");
            QStringList sensorIds;
            for (const auto &value : ids) {
                const QString key = QString::number(value.toInt());
                if (!integer(value, 1, INT_MAX) || sensorIds.contains(key))
                    return ToolResult::invalid("Expected unique positive sensor IDs");
                sensorIds.append(key);
            }
            const auto joined = QJniObject::fromString(sensorIds.join(','));
            return json(QJniObject::callStaticObjectMethod(bridge, "sample",
                "(Landroid/content/Context;Ljava/lang/String;IIZ)Ljava/lang/String;",
                context().object(), joined.object<jstring>(), jint(duration.toInt()), jint(interval.toInt(100)),
                jboolean(false)));
        });
        AndroidTools::bindWorker(wait, pool, [bridge](const QJsonObject &args) {
            const auto id = args.value("sensor_id");
            const auto timeout = args.value("timeout_ms");
            if (args.size() != 2 || !integer(id, 1, INT_MAX) || !integer(timeout, 50, 20000))
                return ToolResult::invalid("Expected a sensor_id and timeout_ms");
            const auto key = QJniObject::fromString(QString::number(id.toInt()));
            return json(QJniObject::callStaticObjectMethod(bridge, "sample",
                "(Landroid/content/Context;Ljava/lang/String;IIZ)Ljava/lang/String;",
                context().object(), key.object<jstring>(), jint(timeout.toInt()), jint(100), jboolean(true)));
        });
    }
#else
    Q_UNUSED(executable);
#endif
    list.requiredCapability = "sensors";
    sample.requiredCapability = "sensors";
    wait.requiredCapability = "sensors";
    orientation.requiredCapability = "sensors";
    return {list, sample, wait, orientation};
}
