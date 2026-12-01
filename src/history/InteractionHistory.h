#pragma once

#include <QAbstractListModel>
#include <QJsonObject>
#include <QList>
#include <QtQmlIntegration/qqmlintegration.h>

class InteractionHistory : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Provided by the application")
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit InteractionHistory(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QString error() const { return m_error; }
    QString latestToolFailure(const QString &tool) const;
    void append(QJsonObject entry);
    Q_INVOKABLE void clear();

signals:
    void errorChanged();

private:
    /// Reload the atomically replaced history when another app process changes it.
    void reload();
    bool save(const QList<QJsonObject> &entries);
    void setError(const QString &error);
    QList<QJsonObject> m_entries;
    QString m_path;
    QString m_error;
};
