#pragma once

#include "features/Tool.h"

class AppPermissions;

class DeviceCapabilities
{
public:
    static Tool tool(const ToolList &tools, const AppPermissions &permissions,
                     std::function<bool()> hasVisibleWindow);

private:
    static QJsonObject snapshot(const ToolList &tools, const AppPermissions &permissions,
                                bool visible);
};
