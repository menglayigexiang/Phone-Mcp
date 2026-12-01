#include "McpServer.h"
#include "audio/AudioTools.h"
#include "audio/AudioCaptureTools.h"
#include "camera/CameraTools.h"
#include "camera/CameraControlTools.h"
#include "sms/SmsTools.h"
#include "location/LocationTools.h"
#include "sensors/SensorTools.h"
#include "telephony/TelephonyTools.h"
#include "device-capabilities/DeviceCapabilities.h"
#include "feature-status/FeatureStatus.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"

#ifdef Q_OS_ANDROID
#include "audio/AudioClient.h"
#include "background/AndroidServiceLink.h"
#include "camera/CameraChannel.h"
#include <QJniObject>
#include <QTimer>
#include <QtCore/private/qandroidextras_p.h>
#include <cstring>
#endif

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QVariant>

static ToolList applicationTools(CameraChannel *camera = nullptr, AudioClient *audio = nullptr,
                                 bool executable = false)
{
    Tool ping{toolDefinition("ping", "Check whether Phone MCP is reachable."),
              QObject::tr("连接检测"), {}, {}, false};
    ping.run = [](const QJsonObject &args) {
        if (!args.isEmpty())
            return QtFuture::makeReadyValueFuture(ToolResult::invalid("Expected the ping tool without arguments"));
        return QtFuture::makeReadyValueFuture(ToolResult{
            {{"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", "pong"}}}}}, {}});
    };
    ToolList tools{ping, cameraTool(camera)};
    tools.append(audioTools(audio));
    tools.append(smsTools(executable));
    tools.append(cameraControlTools(executable));
    tools.append(audioCaptureTools(executable));
    tools.append(locationTools(executable));
    tools.append(telephonyTools(executable));
    tools.append(sensorTools(executable));
    return tools;
}

#ifdef Q_OS_ANDROID
/// Service entry point selected only by the non-exported Android service's manifest arguments.
static int runService(int argc, char **argv)
{
    QAndroidService app(argc, argv);
    app.setApplicationName(QStringLiteral("Phone MCP"));
    AndroidServiceLink link;
    const auto stopHost = [] {
        const auto service = QNativeInterface::QAndroidApplication::context();
        if (service.isValid()) service.callMethod<void>("stopSelf");
    };
    if (!link.host()) {
        QTimer::singleShot(0, &app, stopHost);
        return app.exec();
    }
    CameraChannel camera(link);
    AudioClient audio;
    auto tools = applicationTools(&camera, &audio, true);
    AppPermissions permissions(tools);
    tools.append(DeviceCapabilities::tool(tools, permissions, [&link] { return link.hasVisibleWindow(); }));
    InteractionHistory history;
    McpServer server(permissions, history, tools, link, false);
    QObject::connect(&server, &McpServer::stateChanged, &app, [&] {
        link.publish(server.running(), server.addresses(), server.error());
    });
    server.start();
    // Give the activity time to receive a failed bind result before dismissing the notification.
    if (!server.running()) QTimer::singleShot(2500, &app, stopHost);
    return app.exec();
}
#endif

int main(int argc, char *argv[])
{
#ifdef Q_OS_ANDROID
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--mcp-service") == 0) return runService(argc, argv);
        if (std::strcmp(argv[i], "--audio-service") == 0) return runAudioProcess(argc, argv);
    }
#endif
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Phone MCP"));
    auto tools = applicationTools();
    AppPermissions permissions(tools);
#ifndef Q_OS_ANDROID
    tools.append(DeviceCapabilities::tool(tools, permissions, [] {
        return QGuiApplication::applicationState() == Qt::ApplicationActive;
    }));
#endif
    InteractionHistory history;
#ifdef Q_OS_ANDROID
    CameraService camera;
    AndroidServiceLink link;
    CameraChannel cameraWindow(link, &camera);
    McpServer server(permissions, history, tools, link, true);
#else
    McpServer server(permissions, history, tools);
#endif
    FeatureStatus featureStatus(server, permissions, history, tools);
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"server", QVariant::fromValue(&server)},
                                 {"permissions", QVariant::fromValue(&permissions)},
                                 {"history", QVariant::fromValue(&history)},
                                 {"featureStatus", QVariant::fromValue(&featureStatus)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("PhoneMcp", "Main");
#ifdef Q_OS_ANDROID
    if (!engine.rootObjects().isEmpty()) link.attachWindow();
#endif
    return app.exec();
}
