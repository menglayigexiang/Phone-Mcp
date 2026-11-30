#include "AudioService.h"

#include <QUrl>

AudioService::AudioService()
{
    m_player.setAudioOutput(&m_output);
    connect(&m_player, &QMediaPlayer::mediaStatusChanged, this, [this](QMediaPlayer::MediaStatus status) {
        if (!m_audio.isOpen() || m_player.mediaStatus() != status)
            return;
        if (status == QMediaPlayer::EndOfMedia)
            clear("finished");
        else if (status == QMediaPlayer::InvalidMedia)
            clear("failed", m_player.errorString().isEmpty() ? QStringLiteral("Invalid audio.") : m_player.errorString());
    }, Qt::QueuedConnection);
    connect(&m_player, &QMediaPlayer::errorOccurred, this, [this](QMediaPlayer::Error error, const QString &) {
        if (m_audio.isOpen() && m_player.error() == error)
            clear("failed", m_player.errorString());
    }, Qt::QueuedConnection);
}

QJsonObject AudioService::play(const QString &format, const QString &base64)
{
    if (!m_player.isAvailable())
        return {{"state", "failed"}, {"error", "Audio playback is unavailable on this device."}};
    if (m_audio.isOpen())
        return {{"state", m_state}, {"error", "Audio is already active. Stop it before playing another upload."}};
    if (format != "mp3" && format != "wav" && format != "m4a")
        return {{"state", "rejected"}, {"error", "Supported formats are mp3, wav and m4a."}};
    if (base64.isEmpty() || base64.size() > maxBase64Length)
        return {{"state", "rejected"}, {"error", "Audio must be non-empty and at most 8 MiB before Base64 encoding."}};

    auto decoded = QByteArray::fromBase64Encoding(base64.toLatin1(), QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || decoded.decoded.isEmpty() || decoded.decoded.size() > maxAudioBytes)
        return {{"state", "rejected"}, {"error", "Invalid Base64 audio or decoded audio exceeds 8 MiB."}};

    m_audio.setData(decoded.decoded);
    m_audio.open(QIODevice::ReadOnly);
    m_state = "loading";
    m_error.clear();
    m_player.setSourceDevice(&m_audio, QUrl(QStringLiteral("upload.%1").arg(format)));
    m_player.play();
    return status();
}

QJsonObject AudioService::stop()
{
    if (m_audio.isOpen())
        clear("stopped");
    return status();
}

QJsonObject AudioService::status() const
{
    const auto state = m_player.isPlaying() ? QStringLiteral("playing") : m_state;
    QJsonObject result{{"state", state}};
    if (!m_error.isEmpty())
        result.insert("error", m_error);
    return result;
}

void AudioService::clear(const QString &state, const QString &error)
{
    m_player.stop();
    m_player.setSource(QUrl());
    m_audio.close();
    m_audio.setData(QByteArray());
    m_state = state;
    m_error = error;
}
