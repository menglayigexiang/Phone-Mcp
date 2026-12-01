#include "AudioTools.h"

#include <QObject>

#ifdef Q_OS_ANDROID
#include "AudioClient.h"
#endif

ToolList audioTools(AudioClient *audio)
{
    Tool play{toolDefinition("audio_play", "Play Base64-encoded audio on the phone. The upload is discarded when playback ends.", {
        {"format", QJsonObject{{"type", "string"}, {"enum", QJsonArray{"mp3", "wav", "m4a"}}}},
        {"data", QJsonObject{{"type", "string"}, {"description", "Raw Base64, up to 8 MiB decoded."},
                             {"maxLength", 4 * ((8 * 1024 * 1024 + 2) / 3)}}}
    }, {"format", "data"}), QObject::tr("音频播放")};
    Tool stop{toolDefinition("audio_stop", "Stop playback and discard the uploaded audio.")};
    Tool status{toolDefinition("audio_status", "Get the phone's audio playback state.")};
    play.summarizeArguments = [](QJsonObject &args) {
        if (!args.value("data").isString())
            return;
        const auto base64 = args.value("data").toString();
        const qsizetype padding = base64.endsWith(u"==") ? 2 : base64.endsWith(u'=') ? 1 : 0;
        args.insert("data", QJsonObject{{"type", "audio"}, {"format", args.value("format").toString()},
                                        {"bytes", qMax(qsizetype(0), base64.size() * 3 / 4 - padding)}});
    };

#ifdef Q_OS_ANDROID
    if (audio) {
        play.run = [audio](const QJsonObject &args) {
            if (args.size() != 2 || !args.value("format").isString() || !args.value("data").isString())
                return QtFuture::makeReadyValueFuture(ToolResult::invalid("Expected string arguments format and data"));
            return audio->call("play", args);
        };
        const auto bind = [audio](const QString &operation) {
            return [audio, operation](const QJsonObject &args) {
                if (!args.isEmpty())
                    return QtFuture::makeReadyValueFuture(ToolResult::invalid("Expected no arguments"));
                return audio->call(operation, {});
            };
        };
        stop.run = bind("stop");
        status.run = bind("status");
    }
#else
    Q_UNUSED(audio);
#endif
    return {play, stop, status};
}
