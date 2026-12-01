#pragma once

#include "features/Tool.h"

#include <QObject>
#include <QSet>
#include <QVariantList>
#include <QtQmlIntegration/qqmlintegration.h>

class AppPermissions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(int grantedCount READ grantedCount NOTIFY changed)
    Q_PROPERTY(bool requesting READ requesting NOTIFY changed)
    Q_PROPERTY(QString feedback READ feedback NOTIFY changed)

public:
    int grantedCount() const { return m_grantedCount; }
    bool requesting() const { return m_requesting; }
    QString feedback() const { return m_feedback; }
    /// Ask Android for the currently missing permissions in one user-initiated transaction.
    Q_INVOKABLE void requestAllMissing();
    explicit AppPermissions(const ToolList &tools, QObject *parent = nullptr);
    QVariantList entries() const { return m_entries; }
    QString missingPermission(const Tool &tool) const;
    Q_INVOKABLE void request(const QString &key);

signals:
    void changed();

private:
    struct Permission {
        QString key;
        QString label;
        QString feature;
    };
    QList<Permission> m_permissions;
    QSet<QString> m_permissionKeys;
    void refresh();
    bool granted(const QString &key) const;
    void requestKeys(const QStringList &keys);
    int m_grantedCount = 0;
    bool m_requesting = false;
    QString m_feedback;
    QVariantList m_entries;
};
