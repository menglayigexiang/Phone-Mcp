#include "McpServer.h"

#include <QGuiApplication>
#include <QHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponse>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QTcpServer>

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

QHttpServerResponse handleRequest(const QHttpServerRequest &request)
{
    // Native MCP clients omit Origin. The app does not serve browser clients.
    if (request.headers().contains("Origin"))
        return QHttpServerResponse(Status::Forbidden);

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
        return rpcReply(id, "result", {{"tools", QJsonArray{tool}}});
    }
    if (method == "tools/call") {
        const auto arguments = params.value("arguments");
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
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended)
            stop();
    });
}

McpServer::~McpServer() = default;

bool McpServer::running() const { return m_server != nullptr; }
QStringList McpServer::addresses() const { return m_addresses; }
QString McpServer::error() const { return m_error; }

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
    if (!server->route("/mcp", &handleRequest) || !server->bind(listener.get())) {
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
