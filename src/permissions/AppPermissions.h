#pragma once

#include <QObject>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

class AppPermissions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)

public:
    explicit AppPermissions(QObject *parent = nullptr);
    QVariantList entries() const { return m_entries; }
    QString missingPermission(const QString &tool) const;
    Q_INVOKABLE void request(const QString &key);

signals:
    void changed();

private:
    void refresh();
    bool granted(const QString &key) const;
    QVariantList m_entries;
};
