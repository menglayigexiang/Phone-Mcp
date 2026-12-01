#include "DeviceCapabilities.h"

#include "permissions/AppPermissions.h"

#ifdef Q_OS_ANDROID
#include "background/AndroidTools.h"
#endif

#include <QSysInfo>

Tool DeviceCapabilities::tool(const ToolList &tools, const AppPermissions &permissions,
                              std::function<bool()> hasVisibleWindow)
{
    Tool capability{toolDefinition("device_capabilities",
        "Report Android hardware support and current tool availability, including tools hidden by permissions or foreground requirements."),
        {}, {}, {}, false};
    capability.run = [&tools, &permissions, hasVisibleWindow = std::move(hasVisibleWindow)](const QJsonObject &args) {
        if (!args.isEmpty())
            return QtFuture::makeReadyValueFuture(ToolResult::invalid("Expected no arguments"));
        return QtFuture::makeReadyValueFuture(ToolResult::text(
            snapshot(tools, permissions, hasVisibleWindow()), false));
    };
    return capability;
}

QJsonObject DeviceCapabilities::snapshot(const ToolList &tools, const AppPermissions &permissions,
                                         bool visible)
{
    QJsonObject hardware;
    QString hardwareStatus = QStringLiteral("not_supported");
#ifdef Q_OS_ANDROID
    const auto result = AndroidTools::call("com/phonemcp/app/device/HardwareCapabilities", "snapshot");
    const auto data = result.payload.value("structuredContent").toObject();
    if (data.contains("error")) {
        hardwareStatus = QStringLiteral("unknown");
    } else {
        hardware = data;
        hardwareStatus = QStringLiteral("available");
    }
#endif

    QJsonArray states;
    for (const auto &tool : tools) {
        const bool needsWindow = !tool.windowRequiredMessage.isEmpty();
        const auto permission = permissions.missingPermission(tool);
        const auto feature = hardware.value(tool.requiredCapability);
        const bool hardwareMissing = feature.isBool() && !feature.toBool();
        const bool listed = bool(tool.run) && (!needsWindow || visible) && permission.isEmpty();
        QJsonObject row{{"name", tool.name()}, {"listed", listed}, {"requires_foreground", needsWindow}};
        if (!tool.requiredCapability.isEmpty())
            row.insert("required_capability", tool.requiredCapability);

        if (!tool.run || hardwareMissing) {
            row.insert("status", "unsupported");
            row.insert("reason", hardwareMissing ? "Required hardware is unavailable." : "Tool is unavailable on this platform.");
            row.insert("recovery", "use_supported_device");
        } else if (!permission.isEmpty()) {
            row.insert("status", "permission_required");
            row.insert("reason", permission);
            row.insert("recovery", "grant_permission_on_phone");
        } else if (needsWindow && !visible) {
            row.insert("status", "foreground_required");
            row.insert("reason", tool.windowRequiredMessage);
            row.insert("recovery", "open_phone_mcp");
        } else {
            row.insert("status", "available");
        }
        states.append(row);
    }
    return {{"platform", QSysInfo::productType()}, {"os_version", QSysInfo::productVersion()},
            {"window_visible", visible}, {"hardware_status", hardwareStatus},
            {"hardware", hardware}, {"tools", states}};
}
