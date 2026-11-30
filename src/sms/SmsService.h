#pragma once

#include <QJsonObject>

class SmsService
{
public:
    static QJsonObject list(const QJsonObject &arguments);
    static QJsonObject send(const QJsonObject &arguments);
    static void requestPermissions();
};
