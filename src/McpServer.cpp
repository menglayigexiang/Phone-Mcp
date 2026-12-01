#include "McpServer.h"
#include "config-export/CcSwitchConfig.h"
#include "history/InteractionHistory.h"
#include "permissions/AppPermissions.h"
#include "features/Tool.h"

#ifdef Q_OS_ANDROID
#include "background/AndroidServiceLink.h"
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
#include <QTcpServer>
#include <QTimer>
#include <QFutureWatcher>
#include <QPromise>
#include <optional>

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

QJsonObject historyEntry(const QHttpServerRequest &request, QJsonObject message, const ToolList &tools);

const Tool *findTool(const ToolList &tools, const QString &name)
{
    for (const auto &tool : tools)
        if (tool.name() == name)
            return &tool;
    return nullptr;
}

QHttpServerResponse handleRequest(const QHttpServerRequest &request, const DeviceSettings &settings,
                                  std::optional<QFuture<QHttpServerResponse>> &pending, QJsonObject &entry,
                                  const AppPermissions &permissions, const ToolList &tools,
                                  bool visible, QObject *context)
{
    // Native MCP clients omit Origin. The app does not serve browser clients.
    if (request.headers().contains("Origin"))
        return QHttpServerResponse(Status::Forbidden);

    const QString token = settings.token();
    if (token.isEmpty() || request.value("Authorization") != "Bearer " + token.toLatin1())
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
    constexpr qsizetype requestLimit = 4 * ((8 * 1024 * 1024 + 2) / 3) + 64 * 1024;
    if (request.body().size() > requestLimit)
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
    entry = historyEntry(request, message, tools);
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
            {"serverInfo", QJsonObject{{"name", settings.serverKey()}, {"title", settings.name()},
                                       {"version", "0.1.0"}}},
            {"instructions", QObject::tr("本连接控制的手机：%1。仅在目标设备匹配时调用工具。").arg(settings.name())}
        });
    }
    if (method == "ping")
        return rpcReply(id, "result", {});
    if (method == "tools/list") {
        QJsonArray available;
        for (const auto &tool : tools) {
            if (!tool.run || (!tool.windowRequiredMessage.isEmpty() && !visible)
                || !permissions.missingPermission(tool).isEmpty())
                continue;
            auto definition = tool.definition;
            definition.insert("description", settings.name() + QStringLiteral(" · ")
                              + definition.value("description").toString());
            available.append(definition);
        }
        return rpcReply(id, "result", {{"tools", available}});
    }
    if (method == "tools/call") {
        const auto arguments = params.value("arguments");
        const auto name = params.value("name").toString();
        const auto *tool = findTool(tools, name);
        if (!tool || !tool->run)
            return rpcError(id, -32602, "Expected the ping tool without arguments");
        if (!tool->windowRequiredMessage.isEmpty() && !visible)
            return rpcError(id, missingPermissionCode, tool->windowRequiredMessage);
        const auto missing = permissions.missingPermission(*tool);
        if (!missing.isEmpty())
            return rpcError(id, missingPermissionCode, missing);
        if (!arguments.isUndefined() && !arguments.isObject()) {
            return rpcError(id, -32602, name == "ping" ? "Expected the ping tool without arguments"
                                                        : "Expected a JSON arguments object");
        }

        auto result = std::make_shared<QPromise<QHttpServerResponse>>();
        result->start();
        pending = result->future();
        auto *watcher = new QFutureWatcher<ToolResult>(context);
        auto *deadline = new QTimer(watcher);
        deadline->setSingleShot(true);
        const auto finish = [result, watcher, deadline](QHttpServerResponse response) {
            if (result->future().isFinished())
                return;
            deadline->stop();
            result->addResult(std::move(response));
            result->finish();
            watcher->deleteLater();
        };
        QObject::connect(deadline, &QTimer::timeout, watcher, [id, finish] {
            finish(rpcReply(id, "result", ToolResult::text({{"error", "Tool did not respond in time."}}, true).payload));
        });
        QObject::connect(watcher, &QFutureWatcher<ToolResult>::finished, watcher, [id, watcher, finish] {
            try {
                if (watcher->future().resultCount() > 0) {
                    const auto reply = watcher->result();
                    finish(reply.invalidArguments.isEmpty()
                        ? rpcReply(id, "result", reply.payload)
                        : rpcError(id, -32602, reply.invalidArguments));
                    return;
                }
            } catch (...) {
                // The feature failed while producing its result.
            }
            finish(rpcReply(id, "result", ToolResult::text({{"error", "Tool execution failed."}}, true).payload));
        });
        try {
            watcher->setFuture(tool->run(arguments.toObject()));
            deadline->start(25000);
        } catch (...) {
            finish(rpcReply(id, "result", ToolResult::text({{"error", "Tool execution failed."}}, true).payload));
        }
        return QHttpServerResponse(Status::Accepted);
    }
    return rpcError(id, -32601, "Method not found");
}
QJsonObject mediaSummary(const QString &type, const QString &encoding, QStringView base64)
{
    const qsizetype padding = base64.endsWith(u"==") ? 2 : base64.endsWith(u'=') ? 1 : 0;
    return {{"type", type}, {"format", encoding},
            {"bytes", qMax(qsizetype(0), base64.size() * 3 / 4 - padding)}};
}

QJsonObject historyEntry(const QHttpServerRequest &request, QJsonObject message, const ToolList &tools)
{
    const auto method = message.value("method").toString();
    auto params = message.value("params").toObject();
    const auto tool = method == "tools/call" ? params.value("name").toString() : QString{};
    if (const auto *feature = findTool(tools, tool); feature && feature->summarizeArguments) {
        auto args = params.value("arguments").toObject();
        feature->summarizeArguments(args);
        params.insert("arguments", args);
        message.insert("params", params);
    }
    return {{"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)},
            {"source", request.remoteAddress().toString()}, {"method", method},
            {"tool", tool}, {"request", message}};
}

void completeHistory(InteractionHistory &history, QJsonObject entry, const QHttpServerResponse &response,
                     const ToolList &tools)
{
    if (entry.isEmpty())
        return;
    auto payload = QJsonDocument::fromJson(response.data()).object();
    auto result = payload.value("result").toObject();
    if (const auto *tool = findTool(tools, entry.value("tool").toString()); tool && tool->summarizeResult)
        tool->summarizeResult(result);
    auto content = result.value("content").toArray();
    for (qsizetype i = 0; i < content.size(); ++i) {
        const auto item = content.at(i).toObject();
        if (item.value("type") == "image" && item.value("data").isString()) {
            content.replace(i, mediaSummary(QStringLiteral("image"), item.value("mimeType").toString(),
                                            item.value("data").toString()));
        } else if (item.value("type") == "resource") {
            const auto resource = item.value("resource").toObject();
            if (resource.value("blob").isString()) {
                content.replace(i, mediaSummary(QStringLiteral("resource"), resource.value("mimeType").toString(),
                                                resource.value("blob").toString()));
            }
        }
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
                     const ToolList &tools, AndroidServiceLink &link, bool mirror, QObject *parent)
    : QObject(parent), m_permissions(permissions), m_history(history), m_tools(tools), m_link(link), m_mirror(mirror)
#else
McpServer::McpServer(AppPermissions &permissions, InteractionHistory &history, const ToolList &tools, QObject *parent)
    : QObject(parent), m_permissions(permissions), m_history(history), m_tools(tools)
#endif
{
#ifdef Q_OS_ANDROID
    if (m_mirror)
        connect(&link, &AndroidServiceLink::changed, this, &McpServer::stateChanged);
#else
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationHidden || state == Qt::ApplicationSuspended)
            stop();
    });
#endif
}

McpServer::~McpServer() = default;

bool McpServer::running() const
{
#ifdef Q_OS_ANDROID
    if (m_mirror) return m_link.running();
#endif
    return m_server != nullptr;
}

bool McpServer::starting() const
{
#ifdef Q_OS_ANDROID
    return m_mirror && m_link.starting();
#else
    return false;
#endif
}

QStringList McpServer::addresses() const
{
#ifdef Q_OS_ANDROID
    if (m_mirror) return m_link.addresses();
#endif
    return m_addresses;
}

QString McpServer::error() const
{
#ifdef Q_OS_ANDROID
    if (m_mirror) return m_link.error();
#endif
    return m_error;
}

QString McpServer::accessToken() const { return m_settings.token(); }

bool McpServer::saveDeviceName(const QString &name)
{
    if (!m_settings.saveName(name)) return false;
    emit deviceNameChanged();
    return true;
}

bool McpServer::saveAccessToken(const QString &token)
{
    if (!m_settings.saveToken(token)) return false;
    emit accessTokenChanged();
    return true;
}

bool McpServer::resetAccessToken() { return saveAccessToken(DeviceSettings::defaultToken()); }

void McpServer::copyAccessToken() const
{
    QGuiApplication::clipboard()->setText(accessToken());
}

bool McpServer::copyCcSwitchConfig(const QString &address) const
{
    if (!running() || !addresses().contains(address))
        return false;

    QGuiApplication::clipboard()->setText(CcSwitchConfig::toJson(address, m_settings.serverKey()));
    return true;
}

void McpServer::start()
{
#ifdef Q_OS_ANDROID
    if (m_mirror) {
        m_link.start();
        return;
    }
    if (running()) return;
#else
    if (running() || QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;
#endif

    auto server = std::make_unique<QHttpServer>();
    auto listener = std::make_unique<QTcpServer>();
    if (!listener->listen(QHostAddress::AnyIPv4, port)) {
        m_error = tr("无法启动服务：%1").arg(listener->errorString());
        emit stateChanged();
        return;
    }
    if (!server->route("/mcp", this, [this](const QHttpServerRequest &request) {
            std::optional<QFuture<QHttpServerResponse>> pending;
            QJsonObject entry;
            m_settings.refresh();
            bool visible = false;
#ifdef Q_OS_ANDROID
            visible = m_link.hasVisibleWindow();
#endif
            auto response = handleRequest(request, m_settings, pending, entry, m_permissions,
                                          m_tools, visible, this);
            if (pending) {
                return pending->then(this, [this, entry = std::move(entry)](QHttpServerResponse response) mutable {
                    completeHistory(m_history, std::move(entry), response, m_tools);
                    return response;
                });
            }
            completeHistory(m_history, std::move(entry), response, m_tools);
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
#ifdef Q_OS_ANDROID
    if (m_mirror) {
        m_link.stop();
        return;
    }
#endif
    if (!running())
        return;

    for (auto *listener : m_server->servers())
        listener->close();
    m_server.reset();
    m_addresses.clear();
    emit stateChanged();
}
