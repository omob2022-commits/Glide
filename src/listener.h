#pragma once
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <optional>

struct SherpaOnnxOfflineRecognizer;
struct whisper_context;
struct whisper_vad_context;

// Audio stays in memory. The detector runs on short PipeWire blocks while a
// dedicated worker reuses the same Parakeet weights across all utterances.
class Listener : public QObject {
    Q_OBJECT
  public:
    Listener();
    ~Listener() override;
    void warm();
    void setPause(int preset);
    void start();
    void transcribe(QByteArray pcm);
    void stop();
    bool active() const { return recorder != nullptr; }

  signals:
    void onset();
    void trailing();
    void partial(QString text);
    void completed(QString text, int silenceMs, int decodeMs);
    void failed(QString reason);
    void level(double value);

  private:
    void consume(QByteArray bytes);
    void block(const float *samples, bool voiced);
    void resetVoice();
    void decode(bool final, bool continuation = false);
    QString verifyClose(QString text, const QVector<float> &samples);
    void error(QString message);
    QProcess *recorder = nullptr;
    whisper_vad_context *vad = nullptr;
    QThread thread;
    QObject *worker;
    const SherpaOnnxOfflineRecognizer *model = nullptr;
    whisper_context *verifier = nullptr;
    struct Candidate {
        QString text;
        int ms;
        bool navigation;
    };
    std::optional<Candidate> candidate;
    int pause = 0;
    int endSpeech = 16, navigationPause = 11;
    std::atomic<int> epoch{0};
    QTimer watchdog;
    QByteArray pending;
    QVector<float> audio;
    QString prefix;
    int hot = 0, quiet = 0, lastPartial = 0;
    bool speaking = false, decoding = false;
};
