#include "listener.h"
#include "intent.h"
#include <QRegularExpression>
#include <QDir>
#include <QElapsedTimer>
#include <cmath>
#include <whisper.h>
#include <sherpa-onnx/c-api/c-api.h>
#include <ggml-backend.h>

namespace {
constexpr int blockSize = 512; // Silero consumes 32 ms at 16 kHz.
constexpr int rate = 16000;
constexpr int preroll = 14 * blockSize;
constexpr int startDecode = 6; // Hide inference behind the end-of-speech pause.

const SherpaOnnxOfflineRecognizer *loadRecognizer() {
    auto dir = (QDir::homePath() + "/.local/share/glide/parakeet-v2-int8/").toUtf8();
    auto encoder = dir + "encoder.int8.onnx";
    auto decoder = dir + "decoder.int8.onnx";
    auto joiner = dir + "joiner.int8.onnx";
    auto tokens = dir + "tokens.txt";
    auto provider = "cpu:" + dir + "ort.config";
    for (auto file : {encoder, decoder, joiner, tokens, dir + "encoder.int8.weights", dir + "ort.config"})
        if (!QFileInfo::exists(QString::fromUtf8(file)))
            return nullptr;
    SherpaOnnxOfflineRecognizerConfig config{};
    config.feat_config.sample_rate = rate;
    config.feat_config.feature_dim = 80;
    auto &model = config.model_config;
    model.transducer.encoder = encoder.constData();
    model.transducer.decoder = decoder.constData();
    model.transducer.joiner = joiner.constData();
    model.tokens = tokens.constData();
    model.provider = provider.constData();
    model.model_type = "nemo_transducer";
    model.num_threads = 4;
    config.decoding_method = "greedy_search";
    return SherpaOnnxCreateOfflineRecognizer(&config);
}
} // namespace

Listener::Listener() : worker(new QObject) {
    worker->moveToThread(&thread);
    connect(&thread, &QThread::finished, worker, &QObject::deleteLater);
    thread.start();
    watchdog.setSingleShot(true);
    connect(&watchdog, &QTimer::timeout, this,
            [this] { error(tr("No audio from PipeWire. Check your microphone.")); });
}
Listener::~Listener() {
    stop();
    thread.quit();
    thread.wait();
    if (model)
        SherpaOnnxDestroyOfflineRecognizer(model);
    if (verifier)
        whisper_free(verifier);
    if (vad)
        whisper_vad_free(vad);
}
void Listener::resetVoice() {
    hot = quiet = lastPartial = 0;
    speaking = false;
    audio.clear();
}
void Listener::stop() {
    ++epoch;
    candidate.reset();
    watchdog.stop();
    if (recorder) {
        recorder->disconnect(this);
        recorder->kill();
        recorder->waitForFinished(150);
        recorder->deleteLater();
        recorder = nullptr;
    }
    pending.clear();
    prefix.clear();
    decoding = false;
    resetVoice();
}
void Listener::error(QString message) {
    stop();
    emit failed(message);
}
void Listener::warm() {
    // Loading weights can take longer than the user's first sentence. No
    // PipeWire, network or recording is needed to prepare the decoder.
    QMetaObject::invokeMethod(worker, [this] {
        if (!model)
            model = loadRecognizer();
    });
}
void Listener::start() {
    stop();
    whisper_log_set([](ggml_log_level, const char *, void *) {}, nullptr);
    if (!vad) {
        if (!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU))
            ggml_backend_load_all();
        if (!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU)) {
            error(tr("Speech detection failed."));
            return;
        }
        auto params = whisper_vad_default_context_params();
        params.use_gpu = false;
        params.n_threads = 1;
        auto path = QDir::homePath() + "/.local/share/glide/ggml-silero-v6.2.0.bin";
        vad = whisper_vad_init_from_file_with_params(path.toUtf8().constData(), params);
    }
    if (!vad) {
        error(tr("Live speech models missing. Check the Glide setup."));
        return;
    }
    whisper_vad_reset_state(vad);
    warm();
    recorder = new QProcess(this);
    recorder->setStandardErrorFile(QProcess::nullDevice());
    connect(recorder, &QProcess::readyReadStandardOutput, this, [this] {
        watchdog.start(4000);
        consume(recorder->readAllStandardOutput());
    });
    connect(recorder, &QProcess::errorOccurred, this,
            [this](auto) { error(tr("Cannot start %1.").arg("pw-record")); });
    connect(recorder, &QProcess::finished, this,
            [this] { error(tr("No audio from PipeWire. Check your microphone.")); });
    watchdog.start(5000);
    // A buffered stdout otherwise delivers four 32 ms blocks at once.
    recorder->start("stdbuf", {"-o0", "pw-record", "--raw", "--latency=32ms", "--channels=1", "--rate=16000",
                               "--format=s16", "-"});
}
void Listener::consume(QByteArray bytes) {
    pending += bytes;
    int offset = 0;
    while (pending.size() - offset >= 2 * blockSize) {
        float samples[blockSize], power = 0;
        for (int i = 0; i < blockSize; ++i) {
            qint16 sample;
            memcpy(&sample, pending.constData() + offset, 2);
            offset += 2;
            samples[i] = sample / 32768.f;
            power += samples[i] * samples[i];
        }
        if (!whisper_vad_detect_speech_no_reset(vad, samples, blockSize) || !whisper_vad_n_probs(vad)) {
            error(tr("Speech detection failed."));
            return;
        }
        block(samples, whisper_vad_probs(vad)[0] >= (speaking ? .34f : .57f));
        emit level(qMin(1., 8. * std::sqrt(power / blockSize)));
        if (!recorder)
            return;
    }
    pending.remove(0, offset);
}
void Listener::setPause(int preset) {
    // Silero counts in 32 ms blocks. Patient mode also waits through pauses
    // after a complete-sounding command, e.g. "scroll down ... five times".
    endSpeech = preset == 0 ? 12 : preset == 2 ? 28 : 16;
    navigationPause = preset == 0 ? 9 : preset == 2 ? 28 : 11;
}
void Listener::block(const float *samples, bool voiced) {
    audio.resizeForOverwrite(audio.size() + blockSize);
    std::copy_n(samples, blockSize, audio.end() - blockSize);
    if (!speaking) {
        hot = voiced ? hot + 1 : 0;
        if (audio.size() > preroll)
            audio.remove(0, blockSize);
        if (hot < 2)
            return;
        speaking = true;
        candidate.reset();
        prefix.clear();
        ++epoch;
        decoding = false;
        emit onset();
    }
    if (voiced && quiet >= startDecode) {
        // A mid-sentence pause ended. Invalidate its tentative result and
        // keep the entire utterance for the next pass.
        ++pause;
        candidate.reset();
        decoding = false;
    }
    quiet = voiced ? 0 : quiet + 1;
    if (quiet == startDecode) {
        emit trailing();
        decode(true);
    }
    // Shorten the pause only for a completed, reversible navigation command.
    // A close, dictation or open-ended question gets the full pause.
    if (quiet >= endSpeech || (quiet >= navigationPause && candidate && candidate->navigation)) {
        const int silence = quiet * 32;
        resetVoice();
        if (candidate) {
            auto result = std::move(*candidate);
            candidate.reset();
            prefix.clear();
            emit completed(result.text, silence, result.ms);
        }
    } else if (audio.size() >= 23 * rate && !quiet) {
        // Keep a long dictation as one turn and bound each decoder input.
        decode(true, true);
        audio.clear();
        lastPartial = 0;
    } else if (!decoding && audio.size() - lastPartial >= 2 * rate && quiet < 5) {
        lastPartial = audio.size();
        decode(false);
    }
}
void Listener::transcribe(QByteArray pcm) {
    // One-shot command bar recordings share the live decoder and stay in RAM.
    stop();
    audio.resizeForOverwrite(pcm.size() / 2);
    for (qsizetype i = 0; i < audio.size(); ++i) {
        qint16 sample;
        memcpy(&sample, pcm.constData() + 2 * i, 2);
        audio[i] = sample / 32768.f;
    }
    decode(true);
    audio.clear();
}

QString Listener::verifyClose(QString text, const QVector<float> &samples) {
    // Parakeet sometimes hears the short final word "tab" as "app" or
    // "cab". Require an independent transcription of a whole tab command.
    static const QRegularExpression ambiguous(
        "^(?:hey )?(?:glide )?(?:please )?(?:(?:can|could|will|would) you )?(?:please )?"
        "close (?:(?:this|that|the|my) )?(?:(?:active|current) )?[a-z]+(?: for me)?(?: please)?$");
    auto phrase = text.toLower().remove(QRegularExpression("[.,!?]")).simplified();
    if (samples.size() > 5 * rate || !ambiguous.match(phrase).hasMatch() ||
        phrase.contains(QRegularExpression("\\b(?:tab|tabs|window|application)\\b")))
        return text;
    if (!verifier) {
        auto file = QDir::homePath() + "/.local/share/glide/ggml-base.en.bin";
        if (!QFileInfo::exists(file))
            file = QDir::homePath() + "/.local/share/voxtype/models/ggml-base.en.bin";
        if (!QFileInfo::exists(file))
            return text;
        auto params = whisper_context_default_params();
        params.use_gpu = false;
        verifier = whisper_init_from_file_with_params(file.toUtf8().constData(), params);
    }
    if (!verifier)
        return text;
    auto p = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    p.n_threads = 4;
    p.greedy.best_of = 1;
    p.no_context = p.no_timestamps = p.suppress_nst = true;
    p.print_progress = p.print_realtime = p.print_timestamps = false;
    p.language = "en";
    p.temperature_inc = 0;
    p.audio_ctx = qMax(320, int(samples.size() / 320 + 160));
    if (whisper_full(verifier, p, samples.constData(), samples.size()) || whisper_full_n_segments(verifier) != 1 ||
        whisper_full_get_segment_no_speech_prob(verifier, 0) >= .5f)
        return text;
    auto alternative = QString::fromUtf8(whisper_full_get_segment_text(verifier, 0)).simplified();
    auto command = liveNavigation(alternative);
    return command.value == "Ctrl+w" && command.repetitions == 1 ? alternative : text;
}

void Listener::decode(bool final, bool continuation) {
    decoding = true;
    auto samples = audio;
    // Keep Parakeet's trailing context at 288 ms without making the speaker
    // wait for those extra blocks. Resumed speech still cancels this pass.
    if (speaking && final && !continuation)
        samples.resize(samples.size() + (9 - startDecode) * blockSize, 0.f);
    QMetaObject::invokeMethod(worker, [this, id = epoch.load(), revision = pause, samples = std::move(samples),
                                       final, continuation, silence = speaking ? endSpeech * 32 : 0] {
        if (epoch != id)
            return;
        if (!model)
            model = loadRecognizer();
        if (epoch != id)
            return;
        QElapsedTimer timer;
        timer.start();
        auto *stream = model ? SherpaOnnxCreateOfflineStream(model) : nullptr;
        QString text;
        bool ok = false;
        if (stream) {
            SherpaOnnxAcceptWaveformOffline(stream, rate, samples.constData(), samples.size());
            SherpaOnnxDecodeOfflineStream(model, stream);
            if (auto *result = SherpaOnnxGetOfflineStreamResult(stream)) {
                text = QString::fromUtf8(result->text).simplified();
                SherpaOnnxDestroyOfflineRecognizerResult(result);
                ok = true;
            }
            SherpaOnnxDestroyOfflineStream(stream);
        }
        if (final && !continuation && ok && epoch == id)
            text = verifyClose(text, samples);
        QMetaObject::invokeMethod(
            this, [this, id, revision, ok, text, final, continuation, silence, ms = timer.elapsed()] {
                if (epoch != id || (final && !continuation && revision != pause))
                    return;
                decoding = false;
                if (!ok) {
                    error(tr("Parakeet could not transcribe speech. Check the Glide installation."));
                    return;
                }
                auto result = (prefix + " " + text).simplified();
                if (continuation)
                    prefix = result;
                if (final && !continuation) {
                    if (speaking) {
                        const auto nav = SpokenRequest::parse(result).direct();
                        candidate = Candidate{result, int(ms),
                                              nav.navigation() && canRepeat(nav) && nav.value != "Ctrl+t" &&
                                                  nav.value != "Ctrl+Shift+t"};
                        return;
                    }
                    prefix.clear();
                    emit completed(result, silence, ms);
                } else if (!result.isEmpty())
                    emit partial(result);
            });
    });
}
