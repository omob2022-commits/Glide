#pragma once
#include <QJsonObject>
#include <QProcess>
#include <QTimer>

// Bounded, tool-free ephemeral conversations. Never carry a visual thread
// across a change in target, sharing mode or session.
class Planner : public QObject {
    Q_OBJECT
  public:
    // Stored in user settings. Keep existing values stable when adding models.
    enum Engine { TerraFast = 0, AstraFast = 1, Astra = 2, SolFast = 3 };
    Planner();
    ~Planner() override;
    void refresh();
    void sampleMeter();
    void ask(const QString &prompt, const QByteArray &jpeg, bool live = false, QString scope = {});
    void interpret(const QString &utterance, const QString &app, const QString &navigation = {});
    void setEngine(int choice);
    void forget();
    bool continuing(bool chat, const QString &scope = {}) const;
    static QString messagePrefix(const QString &wire);
    bool warm() const { return ready && !refreshing; }
    bool busy() const { return timeout.isActive(); }
    void cancel();
    int used = -1, weekly = -1;
    qint64 reset = 0;
    bool available = false;
    static int interval(int target, double cost, int remaining, int elapsed);
  signals:
    void limitsChanged();
    void meterChanged();
    void stream(QString text);
    void result(QJsonObject answer);
    void usage(int input, int cached, int output);
    void failed(QString message);

  private:
    void send(int id, QString method, QJsonObject params = {});
    void receive(QJsonObject packet);
    void error(QString message);
    void update(QJsonObject rates);
    void startTurn();
    QProcess *server = nullptr;
    QTimer timeout;
    bool ready = false, refreshing = false;
    bool streaming = false, plain = false, interpreting = false, adjusting = false;
    QString thread, answer, turnId;
    QString target, requestedModel;
    int engine = 0, threadTurns = 0;
};
