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
    Q_PROPERTY(int grantedCount READ grantedCount NOTIFY changed)
    Q_PROPERTY(bool requesting READ requesting NOTIFY changed)
    Q_PROPERTY(QString feedback READ feedback NOTIFY changed)

public:
    int grantedCount() const { return m_grantedCount; }
    bool requesting() const { return m_requesting; }
    QString feedback() const { return m_feedback; }
    /// Ask Android for the currently missing permissions in one user-initiated transaction.
    Q_INVOKABLE void requestAllMissing();
    explicit AppPermissions(QObject *parent = nullptr);
    QVariantList entries() const { return m_entries; }
    QString missingPermission(const QString &tool) const;
    Q_INVOKABLE void request(const QString &key);

signals:
    void changed();

private:
    void refresh();
    bool granted(const QString &key) const;
    void requestKeys(const QStringList &keys);
    int m_grantedCount = 0;
    bool m_requesting = false;
    QString m_feedback;
    QVariantList m_entries;
};
