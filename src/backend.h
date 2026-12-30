#pragma once
#include "bindings.h"
#include "intent.h"
#include "listener.h"
#include "planner.h"
#include <QElapsedTimer>
#include <QImage>
#include <QSettings>
#include <functional>
#include <memory>

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString phase MEMBER phase NOTIFY changed)
    Q_PROPERTY(QString status MEMBER status NOTIFY changed)
    Q_PROPERTY(QString detail MEMBER detail NOTIFY changed)
    Q_PROPERTY(QString preview MEMBER preview NOTIFY changed)
    Q_PROPERTY(QString interfaceKey MEMBER interfaceKey NOTIFY bindingsChanged)
    Q_PROPERTY(QString liveKey MEMBER liveKey NOTIFY bindingsChanged)
    Q_PROPERTY(QString stopKey MEMBER stopKey NOTIFY bindingsChanged)
    Q_PROPERTY(QStringList launchers READ launchers NOTIFY bindingsChanged)
    Q_PROPERTY(QStringList personal READ personal NOTIFY bindingsChanged)
    Q_PROPERTY(QStringList shortcuts READ shortcuts NOTIFY bindingsChanged)
    Q_PROPERTY(QStringList manualKeys READ manualKeys NOTIFY bindingsChanged)
    Q_PROPERTY(QString meter READ meter NOTIFY changed)
    Q_PROPERTY(QString liveMeter READ liveMeter NOTIFY changed)
    Q_PROPERTY(QString stats READ stats NOTIFY changed)
    Q_PROPERTY(bool desktop READ isDesktop NOTIFY changed)
    Q_PROPERTY(bool transparent MEMBER transparent NOTIFY changed)
    Q_PROPERTY(bool editing READ editing NOTIFY changed)
    Q_PROPERTY(QVariantMap prefs MEMBER prefs NOTIFY changed)
    Q_PROPERTY(bool cleared MEMBER cleared NOTIFY changed)
    Q_PROPERTY(bool live MEMBER live NOTIFY changed)
    Q_PROPERTY(bool panel MEMBER panel NOTIFY changed)
    Q_PROPERTY(bool muted MEMBER muted NOTIFY changed)
    Q_PROPERTY(bool paused MEMBER paused NOTIFY changed)
    Q_PROPERTY(bool watching MEMBER watching NOTIFY changed)
    Q_PROPERTY(QString transcript MEMBER transcript NOTIFY changed)
    Q_PROPERTY(QString reply MEMBER reply NOTIFY changed)
    Q_PROPERTY(QVariantList recent MEMBER recent NOTIFY changed)
    Q_PROPERTY(double level MEMBER level NOTIFY volumeChanged)
  public:
    Q_INVOKABLE void toggleLive();
    Q_INVOKABLE void clearText();
    Q_INVOKABLE void forgetSessionText();
    Q_INVOKABLE void recallReply();
    QVariantList recent;
    static bool isClearRequest(QString text);
    bool cleared = false;
    Q_INVOKABLE void controls();
    Q_INVOKABLE void mute();
    Q_INVOKABLE void pauseSharing();
    Q_INVOKABLE void cancelTurn();
    Q_INVOKABLE void endLive();
    Q_INVOKABLE void liveText(QString text);
    bool live = false, panel = false, muted = false, paused = false, watching = false;
    QString transcript, reply;
    double level = 0;
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;
    void start();
    void warmSpeech() { listener.warm(); }
    Q_INVOKABLE void submit(QString text);
    Q_INVOKABLE void stop();
    Q_INVOKABLE void interrupt();
    Q_INVOKABLE void approve();
    Q_INVOKABLE void mic();
    Q_INVOKABLE void setOption(QString key, QVariant value);
    Q_INVOKABLE void refresh();
    QString meter() const;
    QString liveMeter() const;
    QString stats() const;
    QStringList shortcuts() const;
    QStringList manualKeys() const { return keys.manual; }
    Action resolve(const QString &command) const;
    QString chordFor(const Action &a) const { return a.chord(apps); }
    QStringList launchers() const;
    QStringList personal() const;
    Q_INVOKABLE bool addShortcut(QString name, QString choice);
    Q_INVOKABLE void removeShortcut(QString name);
    Q_INVOKABLE void refreshShortcuts();
    void readBindings(const QJsonArray &list);
    QString interfaceKey = "Super + Shift + G", liveKey = "Super + Shift + Z", stopKey = "Super + Alt + Esc";
    bool editing() const;
    bool isDesktop() const { return desktop; }
    QString phase = "idle", status, detail, preview;
    bool transparent = false;
    QVariantMap prefs;
  signals:
    void afterFrame(std::function<void()> job);
    void changed();
    void volumeChanged();
    void bindingsChanged();
    void dictated(QString text);
    void dismiss();

  private:
    using Job = std::function<void()>;
    using Output = std::function<void(QByteArray)>;
    void initLive();
    void beginSpeech();
    void liveAsk();
    void watch();
    void checkWatchedView();
    void liveResult(const QJsonObject &answer);
    void resetTurn();
    void note(QString text);
    void rememberExchange();
    void scheduleHide();
    QTimer hideTimer;
    bool briefReply = false;
    void guardLock();
    bool canSee() const;
    bool control() const;
    Q_SLOT void locked();
    Listener listener;
    QTimer guard;
    QProcess lockCheck;
    QJsonArray conversation;
    QString watchedGoal, watchedId;
    QImage watchedFrame, watchedProbe;
    QRect monitor, focusedRect;
    bool following = false, earlyCapture = false, lastInput = false;
    QElapsedTimer settle, session;
    int initialUsage = -1;
    int unchanged = 0;
    void run(QString program, QStringList args, Output callback, QByteArray input = {}, int limit = 4000);
    void later(int ms, Job job);
    void set(QString state, QString message = {}, QString subtitle = {});
    void finish(QString message, QString info = {});
    void check();
    void observe();
    quint64 overlayTicket = 0;
    QProcess cursorRefresh;
    void refreshPointerFocus();
    void withoutOverlay(Job job);
    void restoreOverlay();
    void readPixels(std::function<void(QImage)> callback);
    void foreground(Job callback, bool initial = false, int retries = 2);
    void capture(std::function<void(QImage)> callback);
    void send();
    void plan(QJsonObject obj);
    bool startNavigation();
    void startDirect(Action input, bool checked = false);
    void interpretIntent(bool verifyClose);
    void intentResult(const QString &name);
    void rememberInput();
    void rememberPointer();
    void addReferences(QJsonObject &context) const;
    void recallNavigation();
    struct Navigation {
        Action input;
        QElapsedTimer when;
        QString window, app;
        int pid;
    };
    QMap<QString, Navigation> navigation;
    struct PointerReference {
        QElapsedTimer when;
        QString window, app, kind;
        int pid = 0;
        QRect bounds, focused;
        QPoint pos;
        QSize image;
    } pointerReference;
    QJsonObject lastAnswer;
    bool revisingAnswer = false;
    bool continueSequence();
    enum class IntentStage { Fresh, Reading, CheckingClose, Visual };
    IntentStage intentStage = IntentStage::Fresh;
    SpokenRequest spoken;
    QString priorNavigation;
    QElapsedTimer cadence, rememberedAt;
    int completedInputs = 0, groupSize = 1, rememberedPid = 0;
    Action remembered;
    QString rememberedTarget, rememberedApp, rememberedPhrase;
    QPoint rememberedCursor;
    void propose();
    void execute();
    void inject();
    void movePointer(QPoint from, QPoint to, int step, int count);
    void cursor(std::function<void(QPoint)> callback);
    void next();
    void transcribe(QByteArray pcm);
    void pauseClock();
    int elapsed() const;
    int pace() const;
    static bool similar(const QImage &before, const QImage &after, QPoint pos, bool localOnly = false);
    QString thumbnail(bool marker) const;
    QString target, app, shared, goal;
    int targetPid = 0, sharedPid = 0;
    QStringList history;
    void applyShortcuts();
    bool tryBinding();
    void sendBinding();
    DesktopBindings keys;
    Bindings apps;
    QVariantMap aliases;
    QProcess shortcutReader;
    Action action;
    QRect bounds;
    QPoint initialCursor;
    QImage frame;
    Planner planner;
    QSettings settings;
    QProcess *process = nullptr;
    QElapsedTimer request, active;
    int generation = 0, steps = 0, spentSeconds = 0, tokens = 0;
    qint64 windowReset = 0;
    double average = 2200;
    bool local = false, approvedFrame = false, desktop = false;
};
