#include "InteractionHistory.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QStandardPaths>

namespace {
constexpr int maxEntries = 500;
constexpr int entryRole = Qt::UserRole + 1;
}

InteractionHistory::InteractionHistory(QObject *parent) : QAbstractListModel(parent)
{
    const auto directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        setError(tr("无法创建交互记录目录。"));
        return;
    }
    m_path = QDir(directory).filePath(QStringLiteral("interaction-history.json"));
    QFile file(m_path);
    if (!file.exists())
        return;
    if (!file.open(QIODevice::ReadOnly)) {
        setError(tr("无法读取交互记录。"));
        return;
    }
    const auto document = QJsonDocument::fromJson(file.readAll());
    if (!document.isArray()) {
        setError(tr("交互记录文件格式无效。"));
        return;
    }
    for (const auto &entry : document.array()) {
        if (entry.isObject())
            m_entries.append(entry.toObject());
        if (m_entries.size() == maxEntries)
            break;
    }
}

int InteractionHistory::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant InteractionHistory::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size() || role != entryRole)
        return {};
    return m_entries.at(index.row()).toVariantMap();
}

QHash<int, QByteArray> InteractionHistory::roleNames() const
{
    return {{entryRole, "entry"}};
}

void InteractionHistory::append(QJsonObject entry)
{
    auto entries = m_entries;
    qsizetype row = 0;
    while (row < entries.size() && entries.at(row).value("time").toString() > entry.value("time").toString())
        ++row;
    if (row >= maxEntries)
        return;
    entries.insert(row, std::move(entry));
    if (entries.size() > maxEntries)
        entries.removeLast();
    save(entries);
    beginInsertRows({}, row, row);
    m_entries.insert(row, entries.at(row));
    endInsertRows();
    if (m_entries.size() > maxEntries) {
        beginRemoveRows({}, maxEntries, maxEntries);
        m_entries.removeLast();
        endRemoveRows();
    }
}

void InteractionHistory::clear()
{
    if (!save({}))
        return;
    beginResetModel();
    m_entries.clear();
    endResetModel();
}

bool InteractionHistory::save(const QList<QJsonObject> &entries)
{
    if (!m_path.isEmpty()) {
        QJsonArray array;
        for (const auto &entry : entries)
            array.append(entry);
        const auto bytes = QJsonDocument(array).toJson(QJsonDocument::Compact);
        QSaveFile file(m_path);
        if (file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit()) {
            setError({});
            return true;
        }
    }
    setError(tr("无法保存交互记录。"));
    return false;
}

void InteractionHistory::setError(const QString &error)
{
    if (m_error == error)
        return;
    m_error = error;
    emit errorChanged();
}
