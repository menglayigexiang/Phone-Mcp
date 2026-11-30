#include "McpServer.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"
#include "sms/SmsService.h"

#ifdef Q_OS_ANDROID
#include "audio/AudioService.h"
#include "camera/CameraService.h"
#endif

#include <QClipboard>
#include <QDateTime>
#include <QFuture>
#include <QGuiApplication>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QSettings>
#include <QTcpServer>
#include <QtConcurrentRun>

namespace {
constexpr quint16 port = 8765;
constexpr int missingPermissionCode = -32001;
using Status = QHttpServerResponse::StatusCode;

bool supportsVersion(const QString &version)
{
    return version == "2025-11-25" || version == "2025-06-18" || version == "2025-03-26";
}

QHttpServerResponse rpcReply(const QJsonValue &id, const QString &key,
                             const QJsonObject &payload, Status status = Status::Ok)
{
    return QHttpServerResponse(QJsonObject{{"jsonrpc", "2.0"}, {"id", id}, {key, payload}}, status);
}

QHttpServerResponse rpcError(const QJsonValue &id, int code, const QString &message,
                             Status status = Status::Ok)
{
    return rpcReply(id, "error", {{"code", code}, {"message", message}}, status);
}

#ifdef Q_OS_ANDROID
QHttpServerResponse textToolResult(const QJsonValue &id, const QJsonObject &result, bool isError)
{
    const auto json = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
    return rpcReply(id, "result", {
        {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", json}}}},
        {"structuredContent", result},
        {"isError", isError}
    });
}

QJsonObject toolDefinition(const QString &name, const QString &description,
                           const QJsonObject &properties = {}, const QJsonArray &required = {})
{
    QJsonObject schema{{"type", "object"}, {"properties", properties}, {"additionalProperties", false}};
    if (!required.isEmpty())
        schema.insert("required", required);
    return {{"name", name}, {"description", description}, {"inputSchema", schema}};
}
#endif

QJsonObject historyEntry(const QHttpServerRequest &request, QJsonObject message);

QHttpServerResponse handleRequest(const QHttpServerRequest &request, const QString &token,
                                  QFuture<QHttpServerResponse> &pending, QJsonObject &entry,
                                  const AppPermissions &permissions
#ifdef Q_OS_ANDROID
                                  , CameraService &camera, AudioService &audio
#endif
                                  )
{
#ifndef Q_OS_ANDROID
    Q_UNUSED(permissions);
#endif
    // Native MCP clients omit Origin. The app does not serve browser clients.
    if (request.headers().contains("Origin"))
        return QHttpServerResponse(Status::Forbidden);

    if (request.value("Authorization") != "Bearer " + token.toLatin1())
        return QHttpServerResponse(Status::Unauthorized);

    if (request.method() != QHttpServerRequest::Method::Post) {
        QHttpServerResponse response(Status::MethodNotAllowed);
        auto headers = response.headers();
        headers.append("Allow", "POST");
        response.setHeaders(std::move(headers));
        return response;
    }

    const auto version = request.value("MCP-Protocol-Version");
    if (!version.isEmpty() && !supportsVersion(QString::fromLatin1(version)))
        return QHttpServerResponse(Status::BadRequest);

    if (request.value("Content-Type").split(';').first().trimmed().toLower() != "application/json")
        return QHttpServerResponse(Status::UnsupportedMediaType);

#ifdef Q_OS_ANDROID
    if (request.body().size() > AudioService::maxBase64Length + 64 * 1024)
        return rpcError(QJsonValue::Null, -32602, "Request body is too large", Status::PayloadTooLarge);
#endif

    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(request.body(), &parseError);
    const QJsonValue nullId(QJsonValue::Null);
    if (parseError.error != QJsonParseError::NoError)
        return rpcError(nullId, -32700, "Parse error", Status::BadRequest);

    const auto message = document.object();
    const auto id = message.value("id");
    const auto method = message.value("method").toString();
    if (message.value("jsonrpc") != "2.0" || method.isEmpty()
        || (!id.isUndefined() && !id.isDouble() && !id.isString())) {
        return rpcError(nullId, -32600, "Invalid Request", Status::BadRequest);
    }
    entry = historyEntry(request, message);
    if (id.isUndefined())
        return QHttpServerResponse(Status::Accepted);

    const auto params = message.value("params").toObject();
    if (method == "initialize") {
        const auto requested = params.value("protocolVersion").toString();
        if (requested.isEmpty())
            return rpcError(id, -32602, "Missing protocolVersion");
        return rpcReply(id, "result", {
            {"protocolVersion", supportsVersion(requested) ? requested : QStringLiteral("2025-11-25")},
            {"capabilities", QJsonObject{{"tools", QJsonObject{}}}},
            {"serverInfo", QJsonObject{{"name", "Phone MCP"}, {"version", "0.1.0"}}}
        });
    }
    if (method == "ping")
        return rpcReply(id, "result", {});
    if (method == "tools/list") {
        const QJsonObject schema{{"type", "object"}, {"properties", QJsonObject{}},
                                 {"additionalProperties", false}};
        const QJsonObject tool{{"name", "ping"}, {"description", "Check whether Phone MCP is reachable."},
                               {"inputSchema", schema}};
        QJsonArray tools{tool};
#ifdef Q_OS_ANDROID
        if (permissions.missingPermission("camera_capture").isEmpty()) {
            tools.append(toolDefinition("camera_capture", "Take a photo and return it as a JPEG image.", {
                {"facing", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"front", "back"}}, {"default", "back"}}}
            }));
        }
        tools.append(toolDefinition("audio_play", "Play Base64-encoded audio on the phone. The upload is discarded when playback ends.", {
            {"format", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"mp3", "wav", "m4a"}}}},
            {"data", QJsonObject{{"type", "string"}, {"description", "Raw Base64, up to 8 MiB decoded."},
                                 {"maxLength", AudioService::maxBase64Length}}}
        }, {"format", "data"}));
        tools.append(toolDefinition("audio_stop", "Stop playback and discard the uploaded audio."));
        tools.append(toolDefinition("audio_status", "Get the phone's audio playback state."));
        if (permissions.missingPermission("sms_list").isEmpty()) {
            tools.append(QJsonObject{
                {"name", "sms_list"}, {"description", "Read incoming SMS from the Android inbox."},
                {"inputSchema", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"sender", QJsonObject{{"type", "string"}, {"description", "Exact sender match"}}},
                        {"from", QJsonObject{{"type", "string"}, {"format", "date-time"}}},
                        {"to", QJsonObject{{"type", "string"}, {"format", "date-time"}}},
                        {"limit", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 100}, {"default", 20}}}}},
                    {"additionalProperties", false}}}});
        }
        if (permissions.missingPermission("sms_send").isEmpty()) {
            tools.append(QJsonObject{
                {"name", "sms_send"}, {"description", "Send an SMS and wait for Android's send result."},
                {"inputSchema", QJsonObject{
                    {"type", "object"},
                    {"properties", QJsonObject{
                        {"recipient", QJsonObject{{"type", "string"}}},
                        {"body", QJsonObject{{"type", "string"}}}}},
                    {"required", QJsonArray{"recipient", "body"}},
                    {"additionalProperties", false}}}});
        }
#endif
        return rpcReply(id, "result", {{"tools", tools}});
    }
    if (method == "tools/call") {
        const auto arguments = params.value("arguments");
#ifdef Q_OS_ANDROID
        const auto name = params.value("name").toString();
        const auto missing = permissions.missingPermission(name);
        if (!missing.isEmpty())
            return rpcError(id, missingPermissionCode, missing);
        if (!arguments.isUndefined() && !arguments.isObject())
            return rpcError(id, -32602, "Expected a JSON arguments object");
        const auto args = arguments.toObject();
        if (name == "camera_capture") {
            const auto facing = args.value("facing");
            if ((!args.isEmpty() && (args.size() != 1 || facing.isUndefined()))
                || (!facing.isUndefined() && facing != "front" && facing != "back")) {
                return rpcError(id, -32602, "Expected optional facing: front or back");
            }
            pending = camera.capture(facing.toString("back")).then([id](const CameraService::Result &photo) {
                if (!photo.error.isEmpty())
                    return textToolResult(id, {{"error", photo.error}}, true);
                return rpcReply(id, "result", {{"content", QJsonArray{QJsonObject{
                    {"type", "image"}, {"mimeType", "image/jpeg"},
                    {"data", QString::fromLatin1(photo.jpeg.toBase64())}
                }}}});
            });
            return QHttpServerResponse(Status::Accepted);
        }
        if (name == "audio_play") {
            if (args.size() != 2 || !args.value("format").isString() || !args.value("data").isString())
                return rpcError(id, -32602, "Expected string arguments format and data");
            const auto result = audio.play(args.value("format").toString(), args.value("data").toString());
            return textToolResult(id, result, result.contains("error"));
        }
        if (name == "audio_stop" || name == "audio_status") {
            if (!args.isEmpty())
                return rpcError(id, -32602, "Expected no arguments");
            const auto result = name == "audio_stop" ? audio.stop() : audio.status();
            return textToolResult(id, result, false);
        }
        if (name == "sms_list" || name == "sms_send") {
            pending = QtConcurrent::run([id, name, args] {
                const auto result = name == "sms_list" ? SmsService::list(args) : SmsService::send(args);
                return textToolResult(id, result, result.value("status") != "success");
            });
            return QHttpServerResponse(Status::Accepted);
        }
#endif
        if (params.value("name") != "ping"
            || (!arguments.isUndefined() && (!arguments.isObject() || !arguments.toObject().isEmpty()))) {
            return rpcError(id, -32602, "Expected the ping tool without arguments");
        }
        return rpcReply(id, "result", {
            {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", "pong"}}}}
        });
    }
    return rpcError(id, -32601, "Method not found");
}
QJsonObject mediaSummary(const QString &type, const QString &encoding, QStringView base64)
{
    const qsizetype padding = base64.endsWith(u"==") ? 2 : base64.endsWith(u'=') ? 1 : 0;
    return {{"type", type}, {"format", encoding},
            {"bytes", qMax(qsizetype(0), base64.size() * 3 / 4 - padding)}};
}

QJsonObject historyEntry(const QHttpServerRequest &request, QJsonObject message)
{
    const auto method = message.value("method").toString();
    auto params = message.value("params").toObject();
    const auto tool = method == "tools/call" ? params.value("name").toString() : QString{};
    if (tool == "audio_play") {
        auto args = params.value("arguments").toObject();
        if (args.value("data").isString()) {
            const auto base64 = args.value("data").toString();
            args.insert("data", mediaSummary(QStringLiteral("audio"), args.value("format").toString(), base64));
            params.insert("arguments", args);
            message.insert("params", params);
        }
    }
    return {{"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {"source", request.remoteAddress().toString()}, {"method", method},
            {"tool", tool}, {"request", message}};
}

void completeHistory(InteractionHistory &history, QJsonObject entry, const QHttpServerResponse &response)
{
    if (entry.isEmpty())
        return;
    auto payload = QJsonDocument::fromJson(response.data()).object();
    auto result = payload.value("result").toObject();
    auto content = result.value("content").toArray();
    for (qsizetype i = 0; i < content.size(); ++i) {
        const auto item = content.at(i).toObject();
        if (item.value("type") != "image" || !item.value("data").isString())
            continue;
        content.replace(i, mediaSummary(QStringLiteral("image"), item.value("mimeType").toString(),
                                        item.value("data").toString()));
        entry.insert("summary", QObject::tr("????"));
    }
    if (!content.isEmpty()) {
        result.insert("content", content);
        payload.insert("result", result);
    }
    const auto rpcFailure = payload.value("error").toObject();
    const auto error = rpcFailure.value("message").toString();
    const auto toolError = result.value("structuredContent").toObject().value("error").toString();
    if (!error.isEmpty() || !toolError.isEmpty())
        entry.insert("summary", error.isEmpty() ? toolError : error);
    const auto status = static_cast<int>(response.statusCode());
    const bool failed = status >= 400 || payload.contains("error") || result.value("isError").toBool();
    const bool denied = rpcFailure.value("code").toInt() == missingPermissionCode;
    entry.insert("outcome", denied ? "denied" : failed ? "failed" : "success");
    entry.insert("response", QJsonObject{{"httpStatus", status}, {"body", payload}});
    history.append(std::move(entry));
}
}

#ifdef Q_OS_ANDROID
McpServer::McpServer(AppPermissions &permissions, InteractionHistory &history,
                     CameraService &camera, AudioService &audio, QObject *parent)
    : QObject(parent), m_permissions(permissions), m_history(history), m_camera(camera), m_audio(audio)
#else
McpServer::McpServer(AppPermissions &permissions, InteractionHistory &history, QObject *parent)
    : QObject(parent), m_permissions(permissions), m_history(history)
#endif
{
    QSettings settings("PhoneMcp", "PhoneMcp");
    m_accessToken = settings.value("mcp/accessToken").toString();
    if (m_accessToken.isEmpty()) {
        m_accessToken = QStringLiteral("123456");
        settings.setValue("mcp/accessToken", m_accessToken);
    }

    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended)
            stop();
    });
}

McpServer::~McpServer() = default;

bool McpServer::running() const { return m_server != nullptr; }
QStringList McpServer::addresses() const { return m_addresses; }
QString McpServer::error() const { return m_error; }
QString McpServer::accessToken() const { return m_accessToken; }

void McpServer::resetAccessToken()
{
    quint32 randomWords[8];
    QRandomGenerator::system()->fillRange(randomWords);
    m_accessToken = QString::fromLatin1(
        QByteArray(reinterpret_cast<const char *>(randomWords), sizeof(randomWords)).toHex());
    QSettings("PhoneMcp", "PhoneMcp").setValue("mcp/accessToken", m_accessToken);
    emit accessTokenChanged();
}

void McpServer::copyAccessToken() const
{
    QGuiApplication::clipboard()->setText(m_accessToken);
}

void McpServer::start()
{
    if (running() || QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;

    auto server = std::make_unique<QHttpServer>();
    auto listener = std::make_unique<QTcpServer>();
    if (!listener->listen(QHostAddress::AnyIPv4, port)) {
        m_error = tr("无法启动服务：%1").arg(listener->errorString());
        emit stateChanged();
        return;
    }
    if (!server->route("/mcp", this, [this](const QHttpServerRequest &request) {
            QFuture<QHttpServerResponse> pending;
            QJsonObject entry;
            auto response = handleRequest(request, m_accessToken, pending, entry, m_permissions
#ifdef Q_OS_ANDROID
                                          , m_camera, m_audio
#endif
                                          );
            if (pending.isValid()) {
                return pending.then(this, [this, entry = std::move(entry)](QHttpServerResponse response) mutable {
                    completeHistory(m_history, std::move(entry), response);
                    return response;
                });
            }
            completeHistory(m_history, std::move(entry), response);
            return QtFuture::makeReadyValueFuture(std::move(response));
        }) || !server->bind(listener.get())) {
        m_error = tr("无法注册 MCP 服务。");
        emit stateChanged();
        return;
    }
    // QHttpServer::bind takes ownership of the listener on success.
    listener.release();
    m_server = std::move(server);
    m_error.clear();

    for (const auto &address : QNetworkInterface::allAddresses()) {
        if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()
            && !address.isLinkLocal()) {
            m_addresses.append(QStringLiteral("http://%1:%2/mcp").arg(address.toString()).arg(port));
        }
    }
    m_addresses.removeDuplicates();
    m_addresses.sort();
    emit stateChanged();
}

void McpServer::stop()
{
    if (!running())
        return;

#ifdef Q_OS_ANDROID
    m_camera.cancel();
    m_audio.stop();
#endif
    for (auto *listener : m_server->servers())
        listener->close();
    m_server.reset();
    m_addresses.clear();
    emit stateChanged();
}
