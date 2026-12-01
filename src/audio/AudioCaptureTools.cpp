#include "AudioCaptureTools.h"
#include "background/AndroidTools.h"

#include <QObject>
#include <QUuid>

ToolList audioCaptureTools(bool executable)
{
    Tool speak{toolDefinition("audio_speak", "Queue text for the phone's Android speech engine.", {
        {"text", QJsonObject{{"type", "string"}, {"minLength", 1}, {"maxLength", 2000}}},
        {"language", QJsonObject{{"type", "string"}, {"description", "Optional BCP 47 language tag."},
                                 {"minLength", 1}, {"maxLength", 35}}}
    }, {"text"}), QObject::tr("语音播报")};
    Tool start{toolDefinition("audio_record_start", "Start bounded microphone recording. Stop using the returned session ID.", {
        {"max_duration_seconds", QJsonObject{{"type", "integer"}, {"minimum", 1}, {"maximum", 120},
                                              {"default", 30}}}
    }), QObject::tr("开始录音"), "RECORD_AUDIO", QObject::tr("麦克风")};
    Tool stop{toolDefinition("audio_record_stop", "Stop microphone recording and return an embedded AAC/M4A resource.", {
        {"session_id", QJsonObject{{"type", "string"}, {"format", "uuid"}}}
    }, {"session_id"}), QObject::tr("停止录音并取回音频"), "RECORD_AUDIO", QObject::tr("麦克风")};
    Tool recordStatus{toolDefinition("audio_record_status", "Read the state of an audio recording session.", {
        {"session_id", QJsonObject{{"type", "string"}, {"format", "uuid"}}}
    }, {"session_id"}), {}, "RECORD_AUDIO", QObject::tr("麦克风")};
    Tool speechStatus{toolDefinition("audio_speak_status", "Read the Android speech engine state for an utterance.", {
        {"utterance_id", QJsonObject{{"type", "string"}, {"format", "uuid"}}}
    }, {"utterance_id"})};
    start.requiredCapability = "microphone";
    speak.requiredCapability = "tts_engine";
#ifdef Q_OS_ANDROID
    if (executable) {
        using namespace AndroidTools;
        constexpr auto bridge = "com/phonemcp/app/audio/AudioBridge";
        const auto speech = worker(1);
        const auto capture = worker(1);
        const auto queries = worker(2);
        bindIdQuery(recordStatus, queries, bridge, "recordStatus", "session_id");
        bindIdQuery(speechStatus, queries, bridge, "speechStatus", "utterance_id");
        AndroidTools::bindWorker(speak, speech, [bridge](const QJsonObject &args) {
            const auto text = args.value("text").toString();
            const auto language = args.value("language");
            if (args.size() != (language.isUndefined() ? 1 : 2) || text.trimmed().isEmpty() || text.size() > 2000
                || (!language.isUndefined() && (language.toString().isEmpty() || language.toString().size() > 35)))
                return ToolResult::invalid("Expected text (1-2000 characters) and optional language tag");
            const auto words = QJniObject::fromString(text);
            const auto tag = QJniObject::fromString(language.toString());
            return json(QJniObject::callStaticObjectMethod(bridge, "speak",
                "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
                context().object(), words.object<jstring>(), tag.object<jstring>()));
        });
        AndroidTools::bindWorker(start, capture, [bridge](const QJsonObject &args) {
            const auto seconds = args.value("max_duration_seconds");
            if (args.size() != int(args.contains("max_duration_seconds"))
                || (!seconds.isUndefined() && !integer(seconds, 1, 120)))
                return ToolResult::invalid("Expected optional max_duration_seconds from 1 to 120");
            return json(QJniObject::callStaticObjectMethod(bridge, "record",
                "(Landroid/content/Context;I)Ljava/lang/String;", context().object(), jint(seconds.toInt(30))));
        });
        AndroidTools::bindWorker(stop, capture, [bridge](const QJsonObject &args) {
            const auto id = args.value("session_id").toString();
            if (args.size() != 1 || QUuid(id).isNull())
                return ToolResult::invalid("Expected a recording UUID as session_id");
            const auto session = QUuid(id).toString(QUuid::WithoutBraces);
            const auto key = QJniObject::fromString(session);
            return media(QJniObject::callStaticObjectMethod(bridge, "finish",
                "(Ljava/lang/String;)Ljava/lang/String;", key.object<jstring>()),
                session, "audio.m4a", "audio/mp4");
        });
    }
#else
    Q_UNUSED(executable);
#endif
    return {speak, start, stop, recordStatus, speechStatus};
}
