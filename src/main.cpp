#include "McpServer.h"
#include "feature-status/FeatureStatus.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"

#ifdef Q_OS_ANDROID
#include "audio/AudioService.h"
#include "background/AndroidServiceLink.h"
#include "camera/CameraService.h"
#include <QJniObject>
#include <QTimer>
#include <QtCore/private/qandroidextras_p.h>
#include <cstring>
#endif

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QVariant>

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
    AppPermissions permissions;
    InteractionHistory history;
    AudioService audio;
    McpServer server(permissions, history, link, &audio);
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
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--mcp-service") == 0) return runService(argc, argv);
#endif
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Phone MCP"));
    AppPermissions permissions;
    InteractionHistory history;
#ifdef Q_OS_ANDROID
    CameraService camera;
    AndroidServiceLink link;
    McpServer server(permissions, history, link);
#else
    McpServer server(permissions, history);
#endif
    FeatureStatus featureStatus(server, permissions, history);
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"server", QVariant::fromValue(&server)},
                                 {"permissions", QVariant::fromValue(&permissions)},
                                 {"history", QVariant::fromValue(&history)},
                                 {"featureStatus", QVariant::fromValue(&featureStatus)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("PhoneMcp", "Main");
#ifdef Q_OS_ANDROID
    if (!engine.rootObjects().isEmpty()) link.attachWindow(camera);
#endif
    return app.exec();
}
