#pragma once

#include <QAudioOutput>
#include <QBuffer>
#include <QJsonObject>
#include <QMediaPlayer>

class AudioService : public QObject
{
public:
    static constexpr int maxAudioBytes = 8 * 1024 * 1024;
    static constexpr int maxBase64Length = ((maxAudioBytes + 2) / 3) * 4;

    AudioService();
    QJsonObject play(const QString &format, const QString &base64);
    QJsonObject stop();
    QJsonObject status() const;

private:
    void clear(const QString &state, const QString &error = {});

    QBuffer m_audio;
    QAudioOutput m_output;
    QMediaPlayer m_player;
    QString m_state = QStringLiteral("idle");
    QString m_error;
};
