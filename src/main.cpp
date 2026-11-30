#include "McpServer.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"

#ifdef Q_OS_ANDROID
#include "audio/AudioService.h"
#include "camera/CameraService.h"
#endif

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QVariant>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Phone MCP"));
    AppPermissions permissions;
    InteractionHistory history;
#ifdef Q_OS_ANDROID
    CameraService camera;
    AudioService audio;
    McpServer server(permissions, history, camera, audio);
#else
    McpServer server(permissions, history);
#endif
    QQmlApplicationEngine engine;
    engine.setInitialProperties({{"server", QVariant::fromValue(&server)},
                                 {"permissions", QVariant::fromValue(&permissions)},
                                 {"history", QVariant::fromValue(&history)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("PhoneMcp", "Main");
    return app.exec();
}
