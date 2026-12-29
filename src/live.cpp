#include "backend.h"
#include "focus.h"
#include <QDBusConnection>
#include <QJsonDocument>
#include <QRegularExpression>

void Backend::initLive() {
    connect(&listener, &Listener::onset, this, &Backend::beginSpeech);
    connect(&listener, &Listener::level, this, [this](double v) {
        level = v;
        emit volumeChanged();
    });
    connect(&listener, &Listener::partial, this, [this](QString text) {
        if (phase == "hearing") {
            transcript = text;
            emit changed();
        }
    });
    // Sample a reference view just after a pause starts, while recognition
    // is still local. A later pause supersedes it. Nothing is uploaded here.
    connect(&listener, &Listener::trailing, this, [this] {
        if (!canSee() || phase != "hearing" || process || earlyCapture)
            return;
        earlyCapture = true;
        frame = {};
        foreground(
            [this] {
                if (desktop && prefs["scope"].toInt() == 0) {
                    earlyCapture = false;
                    return;
                }
                capture([this](QImage image) {
                    foreground([this, image] {
                        frame = image;
                        earlyCapture = false;
                    });
                });
            },
            true);
    });
    connect(&listener, &Listener::completed, this, [this](QString text, int, int) {
        if (phase == "hearing")
            liveText(text);
        else if (!live && phase == "speech") {
            if (text.isEmpty()) {
                finish(tr("No speech detected."));
                return;
            }
            finish({});
            if (prefs["autoVoice"].toBool())
                submit(text);
            else
                emit dictated(text);
        }
    });
    connect(&listener, &Listener::failed, this, [this](QString message) {
        if (!live) {
            finish(message);
            return;
        }
        cleared = false;
        muted = true;
        cancelTurn();
        reply = message;
        emit changed();
    });
    connect(&planner, &Planner::stream, this, [this](QString text) {
        if (live && phase == "thinking") {
            reply = text;
            emit changed();
        }
    });
    connect(&guard, &QTimer::timeout, this, &Backend::guardLock);
    lockCheck.setStandardErrorFile(QProcess::nullDevice());
    connect(&lockCheck, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) { locked(); });
    connect(&lockCheck, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        auto monitors = QJsonDocument::fromJson(lockCheck.readAllStandardOutput()).array();
        if (!live)
            return;
        if (code || monitors.isEmpty() || Focus::resolve({}, monitors).kind == Focus::Locked) {
            locked();
            return;
        }
        bool awake = false;
        for (const auto &m : monitors)
            awake |= m.toObject()["dpmsStatus"].toBool(true);
        if (!awake)
            locked();
    });
    auto bus = QDBusConnection::systemBus();
    bus.connect("org.freedesktop.login1", {}, "org.freedesktop.login1.Session", "Lock", this, SLOT(locked()));
}

void Backend::guardLock() {
    if (!live)
        return;
    if (lockCheck.state() != QProcess::NotRunning) {
        locked();
        return;
    }
    lockCheck.start("hyprctl", {"-j", "monitors"});
}

void Backend::locked() {
    if (live)
        endLive();
}

bool Backend::canSee() const {
    return live && !panel && !paused && prefs["liveMode"].toInt() != 0;
}
bool Backend::control() const {
    return canSee() && prefs["liveMode"].toInt() == 2;
}

void Backend::toggleLive() {
    if (live) {
        endLive();
        return;
    }
    stop();
    live = true;
    initialUsage = -1;
    session.start();
    if (control())
        prepareKeyboard();
    set("idle");
    refreshShortcuts();
    guard.start(800);
    guardLock();
    planner.refresh();
    listener.start();
}

void Backend::endLive() {
    // Hide the passive layer before resetting its keyboard setting.
    emit dismiss();
    stop();
}

bool Backend::isClearRequest(QString text) {
    // Match the whole spoken request, never a phrase inside a dictation or question.
    text = text.toLower().replace(QRegularExpression("[.,!?…:;]"), " ").simplified();
    static const QRegularExpression command(
        "^(?:hey )?(?:glide )?(?:please )?(?:(?:clear|remove|hide|dismiss|erase) "
        "(?:(?:the|this|your|all|all the) )?(?:(?:on[ -]?screen|purple|chat) )?"
        "(?:text|texts|message|messages|reply|replies|bubbles)"
        "(?: (?:on|from|off)(?: the| my| this)? screen)?|clear (?:the |my )?screen)(?: please)?$");
    return command.match(text).hasMatch();
}

void Backend::clearText() {
    if (live) {
        // An in-flight reply may finish. Keep it in conversation memory, but
        // never repaint it over the desktop until a new turn starts.
        cleared = true;
        emit changed();
    } else {
        stop();
        emit dismiss();
    }
}

void Backend::cancelTurn() {
    if (!live)
        return;
    if (phase == "thinking" && planner.busy())
        planner.cancel();
    resetTurn();
    transcript.clear();
    reply.clear();
    set("idle");
}

void Backend::controls() {
    if (!live)
        return;
    panel = !panel;
    auto last = reply;
    cancelTurn();
    reply = last;
    emit changed();
    if (panel) {
        listener.stop();
        planner.sampleMeter();
    } else {
        if (control())
            prepareKeyboard();
        if (!muted)
            listener.start();
    }
}

void Backend::mute() {
    if (!live)
        return;
    muted = !muted;
    cleared = false;
    cancelTurn();
    if (muted)
        listener.stop();
    else if (!panel)
        listener.start();
}
void Backend::pauseSharing() {
    if (!live)
        return;
    paused = !paused;
    cancelTurn();
    planner.forget();
    conversation = {};
}

void Backend::beginSpeech() {
    if (!live || panel || muted)
        return;
    if (!goal.isEmpty() && !following && !watching)
        note(reply);
    cancelTurn();
    cleared = false;
    set("hearing");
    if (!planner.warm())
        planner.refresh();
}

void Backend::note(QString text) {
    if (goal.isEmpty())
        return;
    conversation.append(QJsonObject{{"user", goal.left(800)}, {"reply", text.left(700)}});
    while (conversation.size() > 8)
        conversation.removeFirst();
}

void Backend::liveText(QString text) {
    if (!live)
        return;
    if (panel)
        controls();
    if (isClearRequest(text)) {
        cancelTurn();
        clearText();
        return;
    }
    cleared = false;
    const bool reference = phase == "hearing" && !earlyCapture && !frame.isNull();
    const auto previousFrame = reference ? frame : QImage();
    const auto previousId = target;
    const bool wasDesktop = desktop;
    cancelTurn();
    if (reference) {
        frame = previousFrame;
        target = previousId;
        desktop = wasDesktop;
    }
    transcript = text.simplified().left(2000);
    if (transcript.isEmpty()) {
        finish(tr("No speech detected."));
        return;
    }
    QString cmd = transcript.toLower();
    cmd.remove(QRegularExpression("[.,!?]"));
    cmd.remove(QRegularExpression("^glide +"));
    if (cmd == "end session" || cmd == "stop listening" || cmd == "stop glide") {
        endLive();
        return;
    }
    if (cmd == "stop" || cmd == "cancel" || cmd == "never mind") {
        cancelTurn();
        return;
    }
    if (cmd == "mute" || cmd == "mute microphone") {
        if (!muted)
            mute();
        else
            cancelTurn();
        return;
    }
    if (cmd == "pause sharing" || cmd == "stop sharing" || cmd == "resume sharing") {
        if (paused == (cmd == "resume sharing"))
            pauseSharing();
        else
            cancelTurn();
        return;
    }
    goal = transcript;
    steps = 0;
    if (control() || bindingQuestion(goal)) {
        set("starting");
        run("hyprctl", {"-j", "binds"}, [this](QByteArray bytes) {
            readBindings(QJsonDocument::fromJson(bytes).array());
            if (tryBinding() || (control() && startNavigation()))
                return;
            liveAsk();
        });
    } else
        liveAsk();
}

void Backend::liveAsk() {
    if (!live || panel)
        return;
    if (!planner.warm()) {
        set("budget");
        planner.refresh();
        return;
    }
    if (!planner.available) {
        planner.cancel();
        finish(tr("Codex is unavailable."));
        return;
    }
    if (!canSee()) {
        frame = {};
        send();
        return;
    }
    set("seeing");
    if (history.isEmpty() && !frame.isNull()) {
        foreground([this] { send(); });
        return;
    }
    foreground(
        [this] {
            // Never silently expand a window-only session to the whole monitor.
            if (desktop && prefs["scope"].toInt() == 0) {
                frame = {};
                send();
                return;
            }
            capture([this](QImage image) {
                foreground([this, image] {
                    if (!frame.isNull() && similar(frame, image, {-1, -1})) {
                        // Local retries allow fast apps to continue immediately
                        // and avoid sending a stale image while a page loads.
                        const int delay = action.name == "open" || action.name == "wait" ? 550 : 210;
                        if (settle.isValid() && settle.elapsed() < delay) {
                            later(65, [this] { liveAsk(); });
                            return;
                        }
                        ++unchanged;
                    } else
                        unchanged = 0;
                    if (unchanged >= 3) {
                        finish(tr("No progress. What should I try next?"));
                        return;
                    }
                    frame = image;
                    send();
                });
            });
        },
        true);
}

void Backend::liveResult(const QJsonObject &answer) {
    if (!action.message.isEmpty()) {
        reply = action.message;
        note(reply);
    }
    if (answer["watch"].toBool() && canSee() && !frame.isNull()) {
        watchedGoal = goal;
        watchedId = target;
        watchedFrame = frame;
        watchedProbe = frame;
        watching = true;
        set("watching");
        later(500, [this] { watch(); });
    } else
        finish(reply);
}

void Backend::watch() {
    if (!watching || !canSee())
        return;
    foreground(
        [this] {
            if (desktop && prefs["scope"].toInt() == 0) {
                later(500, [this] { watch(); });
                return;
            }
            // Only use this sample for local change detection. Hiding the
            // layer on every half-second poll would make the bubbles flash.
            readPixels([this](QImage image) {
                foreground([this, image] {
                    if (watchedId == target && similar(watchedProbe, image, {-1, -1})) {
                        later(500, [this] { watch(); });
                        return;
                    }
                    watchedProbe = image;
                    later(100, [this] { checkWatchedView(); });
                });
            });
        },
        true);
}

void Backend::checkWatchedView() {
    foreground([this] {
        capture([this](QImage clean) {
            foreground([this, clean] {
                if (watchedId == target && similar(watchedFrame, clean, {-1, -1})) {
                    later(500, [this] { watch(); });
                    return;
                }
                watching = false;
                following = true;
                goal = watchedGoal;
                history.clear();
                frame = clean;
                liveAsk();
            });
        });
    });
}
