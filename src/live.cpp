#include "backend.h"
#include "focus.h"
#include <QDBusConnection>
#include <QJsonDocument>
#include <QRegularExpression>

void Backend::initLive() {
    hideTimer.setSingleShot(true);
    connect(&hideTimer, &QTimer::timeout, this, [this] {
        if (live && !panel && phase == "idle")
            clearText();
    });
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
    hideTimer.stop();
    if (live) {
        // An in-flight reply may finish. Keep it in conversation memory, but
        // never repaint it over the desktop until a new turn starts.
        cleared = true;
        emit changed();
        if (!panel)
            refreshPointerFocus();
    } else {
        stop();
        emit dismiss();
    }
}

// Recent is a local view, separate from the smaller context sent to Codex.
// Keep full replies available even when the passive overlay clips or hides them.
void Backend::rememberExchange() {
    if (goal.isEmpty() || reply.isEmpty() || action.name == "type" || action.name == "fill" ||
        action.name == "find" || action.name == "search")
        return;
    const auto literal = liveShortcut(goal).name;
    if (literal == "type" || literal == "find" || literal == "search")
        return;
    const QVariantMap row{{"prompt", goal}, {"answer", reply}};
    if (recent.isEmpty() || recent.front().toMap() != row)
        recent.prepend(row);
    if (recent.size() > 12)
        recent.removeLast();
}

void Backend::forgetSessionText() {
    navigation.clear();
    pointerReference = {};
    lastAnswer = {};
    hideTimer.stop();
    remembered = {};
    rememberedApp.clear();
    rememberedTarget.clear();
    rememberedAt.invalidate();
    rememberedPhrase.clear();
    conversation = {};
    recent.clear();
    planner.forget();
    transcript.clear();
    reply.clear();
    emit changed();
}

void Backend::recallReply() {
    if (!live)
        return;
    if (panel)
        controls();
    cancelTurn();
    cleared = false;
    const auto entry = recent.value(0).toMap();
    transcript = entry.value("prompt").toString();
    reply = entry.value("answer", tr("No recent replies.")).toString();
    briefReply = false;
    scheduleHide();
    emit changed();
    refreshPointerFocus();
}

void Backend::scheduleHide() {
    hideTimer.stop();
    const int mode = prefs["hideAfter"].toInt();
    if (mode == 2 || panel || cleared || reply.isEmpty() || phase != "idle")
        return;
    const int readingTime = qBound(12, 5 + int(reply.size()) / 14, 45);
    hideTimer.start(1000 * (mode == 1 ? 8 : briefReply ? 4 : readingTime));
}

void Backend::cancelTurn() {
    if (!live)
        return;
    hideTimer.stop();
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
    if (panel && !goal.isEmpty() && !watching && !following) {
        // Keep a misheard request editable even when controls interrupt it.
        reply = tr("Interrupted");
        rememberExchange();
    }
    const auto last = reply;
    const auto words = transcript;
    cancelTurn();
    reply = last;
    transcript = words;
    emit changed();
    if (panel) {
        listener.stop();
        planner.sampleMeter();
    } else {
        if (control())
            prepareKeyboard();
        if (!muted)
            listener.start();
        scheduleHide();
    }
}

void Backend::mute() {
    if (!live)
        return;
    muted = !muted;
    navigation.clear();
    pointerReference = {};
    rememberedAt.invalidate();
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
    forgetSessionText();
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
    const auto kind = liveShortcut(goal).name;
    if (kind == "type" || kind == "find" || kind == "search")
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
    static const QRegularExpression recall(
        R"(^(?:show|bring back|repeat|read) (?:(?:me|us) )?(?:(?:your|the|that) )?(?:last |previous )?(?:reply|response|answer|bubbles)(?: again)?$)");
    if (recall.match(requestPhrase(transcript)).hasMatch()) {
        recallReply();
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
    briefReply = false;
    goal = transcript;
    steps = 0;
    // A request about the answer doesn't need a fresh screenshot, even in
    // Control. The text-only planner cannot emit desktop inputs.
    if (!lastAnswer.isEmpty() && answerFollowUp(goal)) {
        revisingAnswer = true;
        frame = {};
        if (navigationLabel(remembered).isEmpty())
            rememberedAt.invalidate();
        liveAsk();
        return;
    }
    if (control()) {
        spoken = SpokenRequest::parse(goal);
        // An ordinal may refer to a list on screen. Only resolve it locally
        // when the last input moved through an ordered set.
        if (spoken.again && (spoken.command.startsWith("next") || spoken.command.startsWith("previous"))) {
            const auto topic = navigationTopic(remembered);
            if (!rememberedAt.isValid() || rememberedAt.elapsed() > 60000 ||
                (topic != "tabs" && topic != "arrows" && topic != "pages" && topic != "history")) {
                spoken.again = false;
                spoken.adjustment = SpokenRequest::None;
            }
        }
        if (!spoken.topic.isEmpty() && !spoken.invalid)
            recallNavigation();
        // Reuse a successful interpretation with new timing. startDirect
        // still checks that this is the original window.
        if (rememberedAt.isValid() && rememberedAt.elapsed() <= 60000 && !rememberedPhrase.isEmpty() &&
            spoken.command == rememberedPhrase)
            spoken.again = true;
        if (rememberedAt.isValid() && rememberedAt.elapsed() <= 60000 && spoken.mayAdjust())
            priorNavigation = navigationLabel(remembered);
        if (!spoken.again && (!nonCommand(goal) || navigationLabel(remembered).isEmpty()))
            rememberedAt.invalidate();
        if (spoken.invalid) {
            finish(tr("How many times and how far apart? Try “five times, one second apart”."));
            return;
        }
    }
    if (control() || bindingQuestion(goal)) {
        set("starting");
        run("hyprctl", {"-j", "binds"}, [this](QByteArray bytes) {
            readBindings(QJsonDocument::fromJson(bytes).array());
            if ((!spoken.scheduled && !spoken.again && tryBinding()) || (control() && startNavigation()))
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
    if (!canSee() || revisingAnswer) {
        frame = {};
        send();
        return;
    }
    set("seeing");
    if (control() && !following && history.isEmpty() && intentStage == IntentStage::Fresh &&
        (!priorNavigation.isEmpty() || spoken.needsIntent())) {
        foreground([this] { interpretIntent(false); }, frame.isNull());
        return;
    }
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
        if (!following && history.isEmpty())
            lastAnswer = QJsonObject{{"question", goal.left(800)}, {"answer", reply}};
        note(reply);
    }
    if (answer["watch"].toBool() && canSee() && !frame.isNull()) {
        rememberExchange();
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

void Backend::interpretIntent(bool verifyClose) {
    if (!priorNavigation.isEmpty() &&
        (target != rememberedTarget || targetPid != rememberedPid || app != rememberedApp)) {
        finish(tr("The previous action was in another window."));
        return;
    }
    if (!verifyClose && desktop) {
        intentStage = IntentStage::Visual;
        liveAsk();
        return;
    }
    if (!control() || following || desktop || nonCommand(goal)) {
        finish(tr("Which tab or window do you mean?"));
        return;
    }
    intentStage = verifyClose ? IntentStage::CheckingClose : IntentStage::Reading;
    set("thinking");
    planner.interpret(goal, app, priorNavigation);
}

void Backend::intentResult(const QString &name) {
    const bool verify = intentStage == IntentStage::CheckingClose;
    intentStage = IntentStage::Visual;
    if (!control() || following || desktop || nonCommand(goal)) {
        finish(tr("Desktop actions need Live Control and screen sharing."));
        return;
    }
    if (name == "screen" && !verify) {
        priorNavigation.clear();
        // Resolve a visual reference on the original window. Only this path
        // gets a screenshot, and there is no second classification attempt.
        foreground([this] {
            capture([this](QImage image) {
                frame = image;
                liveAsk();
            });
        });
        return;
    }
    if (!priorNavigation.isEmpty()) {
        if (name == "same" || name == "small_same")
            spoken.adjustment = SpokenRequest::Further;
        else if (name == "reverse" || name == "small_reverse")
            spoken.adjustment = SpokenRequest::Reverse;
        else {
            finish(tr("Which way should I move?"));
            return;
        }
        spoken.small = name.startsWith("small_");
        spoken.again = true;
        const auto adjusted = spoken.followUp(remembered);
        if (adjusted.name.isEmpty())
            finish(tr("Which way should I move?"));
        else
            startDirect(adjusted, true);
        return;
    }
    const Action input = intentAction(name);
    if (input.name.isEmpty() || (verify && name != "close_window" && name != "close_tab")) {
        finish(verify ? tr("Which tab or window do you mean?") : tr("Which control do you mean?"));
        return;
    }
    startDirect(input, true);
}

void Backend::rememberInput() {
    if (!canRepeat(action))
        return;
    remembered = action;
    if (spoken.adjustment != SpokenRequest::None)
        rememberedPhrase.clear();
    else if (!spoken.again)
        rememberedPhrase = local && intentStage == IntentStage::Visual ? spoken.command : QString();
    remembered.repetitions = groupSize;
    remembered.message.clear();
    const auto topic = navigationTopic(remembered);
    if (!topic.isEmpty()) {
        Navigation entry{remembered, {}, target, app, targetPid};
        entry.when.start();
        navigation.insert(topic, entry);
        if (topic == "arrows" && app.contains("tiktok.com", Qt::CaseInsensitive))
            navigation.insert("scroll", entry);
    }
    rememberedTarget = target;
    rememberedPid = targetPid;
    rememberedApp = app;
    if (action.name == "click") {
        remembered = {"pointer", "click", {}, {}, false};
        rememberedCursor = bounds.topLeft() + QPoint(action.pos.x() * bounds.width() / frame.width(),
                                                     action.pos.y() * bounds.height() / frame.height());
    } else if (action.name == "pointer") {
        rememberedCursor = initialCursor;
    }
    rememberedAt.start();
}

void Backend::recallNavigation() {
    // A named follow-up must never fall through to an unrelated last input.
    rememberedAt.invalidate();
    rememberedPhrase.clear();
    const auto it = navigation.constFind(spoken.topic);
    if (it == navigation.cend() || it->when.elapsed() > 60000)
        return;
    remembered = it->input;
    rememberedAt = it->when;
    rememberedTarget = it->window;
    rememberedPid = it->pid;
    rememberedApp = it->app;
    // startDirect rechecks the window before sending any input.
}

void Backend::rememberPointer() {
    if (desktop || frame.isNull())
        return;
    pointerReference = {{}, target, app, action.name, targetPid, bounds, focusedRect, action.pos, frame.size()};
    pointerReference.when.start();
}

void Backend::addReferences(QJsonObject &context) const {
    QJsonObject labels;
    for (auto it = navigation.cbegin(); it != navigation.cend(); ++it) {
        if (it->when.elapsed() <= 60000 && it->window == target && it->pid == targetPid && it->app == app)
            labels[it.key()] = navigationLabel(it->input);
    }
    if (!labels.isEmpty())
        context["recentDirections"] = labels;
    const auto &p = pointerReference;
    if (p.when.isValid() && p.when.elapsed() <= 30000 && p.window == target && p.pid == targetPid &&
        p.app == app && p.bounds == bounds && p.focused == focusedRect && p.image == frame.size())
        context["lastPointer"] = QJsonObject{{"action", p.kind}, {"x", p.pos.x()}, {"y", p.pos.y()}};
}

bool Backend::continueSequence() {
    // Inner gestures such as a double-click remain a single scheduled item.
    if (local && action.repetitions > 1) {
        --action.repetitions;
        later(action.name == "pointer" ? 65 : 250, [this] { foreground([this] { inject(); }); });
        return true;
    }
    if (!live || action.name == "wait")
        return false;
    if (spoken.count <= 1) {
        if (local || lastInput)
            rememberInput();
        return false;
    }
    if (!completedInputs) {
        cadence.start();
        // Allow a spoken correction to interrupt an ongoing navigation series.
        if (action.navigation() || action.name == "volume")
            rememberInput();
    }
    if (++completedInputs == spoken.count) {
        briefReply = true;
        rememberInput();
        const auto result = tr("Sent %1 of %2").arg(completedInputs).arg(spoken.count);
        if (!local)
            note(result);
        finish(result);
        return true;
    }
    action.repetitions = groupSize;
    restoreOverlay();
    reply = tr("Sent %1 of %2").arg(completedInputs).arg(spoken.count);
    emit changed();
    // Schedule from the first completed input instead of accumulating
    // the latency of every compositor call. Never catch up in a burst.
    const int interval = spoken.intervalMs ? spoken.intervalMs : 250;
    const int delay = qMax(interval / 2, completedInputs * interval - int(cadence.elapsed()));
    QTimer::singleShot(delay, Qt::PreciseTimer, this, [this, epoch = generation] {
        if (epoch != generation || !control() || phase != "acting")
            return;
        if (action.name == "click") {
            cursor([this](QPoint pos) {
                const QPoint to = bounds.topLeft() + QPoint(action.pos.x() * bounds.width() / frame.width(),
                                                            action.pos.y() * bounds.height() / frame.height());
                if ((pos - to).manhattanLength() > 5)
                    finish(tr("Pointer moved. Stopped."));
                else
                    execute();
            });
        } else
            execute();
    });
    return true;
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
