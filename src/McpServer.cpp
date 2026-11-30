#include "McpServer.h"
#include "sms/SmsService.h"

#include <QClipboard>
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

QHttpServerResponse handleRequest(const QHttpServerRequest &request, const QString &token,
                                  QFuture<QHttpServerResponse> &pending)
{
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
        tools.append(QJsonObject{
            {"name", "sms_send"}, {"description", "Send an SMS and wait for Android's send result."},
            {"inputSchema", QJsonObject{
                {"type", "object"},
                {"properties", QJsonObject{
                    {"recipient", QJsonObject{{"type", "string"}}},
                    {"body", QJsonObject{{"type", "string"}}}}},
                {"required", QJsonArray{"recipient", "body"}},
                {"additionalProperties", false}}}});
#endif
        return rpcReply(id, "result", {{"tools", tools}});
    }
    if (method == "tools/call") {
        const auto arguments = params.value("arguments");
#ifdef Q_OS_ANDROID
        const auto name = params.value("name").toString();
        if (name == "sms_list" || name == "sms_send") {
            if (!arguments.isUndefined() && !arguments.isObject())
                return rpcError(id, -32602, "Expected a JSON arguments object");
            pending = QtConcurrent::run([id, name, args = arguments.toObject()] {
                const auto result = name == "sms_list" ? SmsService::list(args) : SmsService::send(args);
                const auto json = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                return rpcReply(id, "result", {
                    {"content", QJsonArray{QJsonObject{{"type", "text"}, {"text", json}}}},
                    {"structuredContent", result},
                    {"isError", result.value("status") != "success"}
                });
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
}

McpServer::McpServer(QObject *parent) : QObject(parent)
{
    m_accessToken = QSettings("PhoneMcp", "PhoneMcp").value("mcp/accessToken").toString();
    if (m_accessToken.isEmpty())
        resetAccessToken();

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

void McpServer::requestSmsPermissions()
{
    SmsService::requestPermissions();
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
            auto response = handleRequest(request, m_accessToken, pending);
            return pending.isValid() ? pending : QtFuture::makeReadyValueFuture(std::move(response));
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

    for (auto *listener : m_server->servers())
        listener->close();
    m_server.reset();
    m_addresses.clear();
    emit stateChanged();
}
