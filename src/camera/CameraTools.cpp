#include "CameraTools.h"

#include <QObject>

#ifdef Q_OS_ANDROID
#include "CameraChannel.h"
#endif

Tool cameraTool(CameraChannel *channel)
{
    Tool tool{toolDefinition("camera_capture", "Take a photo and return it as a JPEG image.", {
        {"facing", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"front", "back"}}, {"default", "back"}}}
    }), QObject::tr("拍照"), "CAMERA", QObject::tr("相机"), true,
        QObject::tr("请先在手机上打开应用窗口再使用相机。")};

#ifdef Q_OS_ANDROID
    if (channel) {
        tool.run = [channel](const QJsonObject &args) {
            const auto facing = args.value("facing");
            if ((!args.isEmpty() && (args.size() != 1 || facing.isUndefined()))
                || (!facing.isUndefined() && facing != "front" && facing != "back")) {
                return QtFuture::makeReadyValueFuture(ToolResult::invalid("Expected optional facing: front or back"));
            }
            return channel->capture(facing.toString("back")).then([](const CameraService::Result &photo) -> ToolResult {
                if (!photo.error.isEmpty())
                    return ToolResult::text({{"error", photo.error}}, true);
                return {{{"content", QJsonArray{QJsonObject{
                    {"type", "image"}, {"mimeType", "image/jpeg"},
                    {"data", QString::fromLatin1(photo.jpeg.toBase64())}
                }}}}, {}};
            });
        };
    }
#else
    Q_UNUSED(channel);
#endif
    tool.requiredCapability = "camera";
    return tool;
}
