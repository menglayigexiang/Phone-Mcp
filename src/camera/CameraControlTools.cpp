#include "CameraControlTools.h"
#include "background/AndroidTools.h"

#include <QObject>
#include <QUuid>

ToolList cameraControlTools(bool executable)
{
    Tool get{toolDefinition("flashlight_get", "Get the current flashlight state."),
             QObject::tr("查询手电筒")};
    Tool set{toolDefinition("flashlight_set", "Turn the phone flashlight on or off.", {
        {"enabled", QJsonObject{{"type", "boolean"}}}
    }, {"enabled"}), QObject::tr("开关手电筒")};
    Tool start{toolDefinition("camera_record_start", "Start recording a bounded MP4 video. Stop using the returned session ID.", {
        {"facing", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"back", "front"}}, {"default", "back"}}},
        {"audio", QJsonObject{{"type", "boolean"}, {"default", false}}},
        {"max_duration_seconds", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 30},
                                              {"default", 15}}}
    }), QObject::tr("开始录像"), "CAMERA", QObject::tr("相机")};
    Tool stop{toolDefinition("camera_record_stop", "Stop video recording and return an embedded MP4 resource (up to 8 MiB).", {
        {"session_id", QJsonObject{{"type", "string"}, {"format", "uuid"}}}
    }, {"session_id"}), QObject::tr("停止录像并取回视频"), "CAMERA", QObject::tr("相机")};
    Tool recordStatus{toolDefinition("camera_record_status", "Read the state of a video recording session.", {
        {"session_id", QJsonObject{{"type", "string"}, {"format", "uuid"}}}
    }, {"session_id"}), {}, "CAMERA", QObject::tr("相机")};
    get.requiredCapability = "flashlight";
    set.requiredCapability = "flashlight";
    start.requiredCapability = "camera";
#ifdef Q_OS_ANDROID
    if (executable) {
        using namespace AndroidTools;
        constexpr auto bridge = "com/phonemcp/app/camera/CameraBridge";
        const auto torch = worker(1);
        const auto video = worker(1);
        bindIdQuery(recordStatus, worker(1), bridge, "recordStatus", "session_id");
        const auto flashlight = [bridge](const QJniObject &enabled) {
            return json(QJniObject::callStaticObjectMethod(bridge, "flashlight",
                "(Landroid/content/Context;Ljava/lang/Boolean;)Ljava/lang/String;",
                context().object(), enabled.object()));
        };
        AndroidTools::bindWorker(get, torch, [flashlight](const QJsonObject &args) {
            return args.isEmpty() ? flashlight({}) : ToolResult::invalid("Expected no arguments");
        });
        AndroidTools::bindWorker(set, torch, [flashlight](const QJsonObject &args) {
            const auto enabled = args.value("enabled");
            if (args.size() != 1 || !enabled.isBool())
                return ToolResult::invalid("Expected a boolean enabled argument");
            return flashlight(QJniObject("java/lang/Boolean", "(Z)V", jboolean(enabled.toBool())));
        });
        AndroidTools::bindWorker(start, video, [bridge](const QJsonObject &args) {
            const auto facing = args.value("facing");
            const auto audio = args.value("audio");
            const auto seconds = args.value("max_duration_seconds");
            if (args.size() != int(args.contains("facing")) + int(args.contains("audio"))
                              + int(args.contains("max_duration_seconds"))
                || (!facing.isUndefined() && facing != "front" && facing != "back")
                || (!audio.isUndefined() && !audio.isBool())
                || (!seconds.isUndefined() && !integer(seconds, 1, 30)))
                return ToolResult::invalid("Expected optional facing, audio and max_duration_seconds");
            return json(QJniObject::callStaticObjectMethod(bridge, "record",
                "(Landroid/content/Context;ZZI)Ljava/lang/String;", context().object(),
                jboolean(facing == "front"), jboolean(audio.toBool()), jint(seconds.toInt(15))));
        });
        AndroidTools::bindWorker(stop, video, [bridge](const QJsonObject &args) {
            const auto id = args.value("session_id").toString();
            if (args.size() != 1 || QUuid(id).isNull())
                return ToolResult::invalid("Expected a recording UUID as session_id");
            const auto session = QUuid(id).toString(QUuid::WithoutBraces);
            const auto key = QJniObject::fromString(session);
            return media(QJniObject::callStaticObjectMethod(bridge, "finish",
                "(Ljava/lang/String;)Ljava/lang/String;", key.object<jstring>()),
                session, "video.mp4", "video/mp4");
        });
    }
#else
    Q_UNUSED(executable);
#endif
    return {get, set, start, stop, recordStatus};
}
