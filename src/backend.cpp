#include "backend.h"
#include "focus.h"
#include <QBuffer>
#include <cmath>
#include <QJsonDocument>
#include <QPainter>
#include <QRegularExpression>
#include <QDateTime>

namespace {
const QVariantMap defaults{{"target", 105},     {"reserve", 5}, {"size", 1024},     {"speed", 1}, {"liveMode", 2},
                           {"liveEngine", 0},   {"scope", 1},   {"captions", true}, {"mode", 2},  {"custom", ""},
                           {"autoVoice", true}, {"top", true},  {"textSize", 1},
                           {"hideAfter", 0},    {"speechPause", 1}};
QByteArray jpeg(const QImage &image) {
    QByteArray bytes;
    QBuffer out(&bytes);
    out.open(QIODevice::WriteOnly);
    image.save(&out, "JPEG", 87);
    return bytes;
}
} // namespace
bool Backend::similar(const QImage &before, const QImage &after, QPoint pos, bool localOnly) {
    if (before.size() != after.size())
        return false;
    auto difference = [](QImage a, QImage b) {
        a = a.scaled(64, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        b = b.scaled(64, 40, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        int changed = 0;
        for (int y = 0; y < 40; y++)
            for (int x = 0; x < 64; x++)
                if (qAbs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y))) > 20)
                    changed++;
        return changed;
    };
    if ((!localOnly || pos.x() < 0) && difference(before, after) > 170)
        return false;
    if (pos.x() < 0)
        return true;
    QRect patch = before.rect().intersected(QRect(pos - QPoint(30, 20), QSize(61, 41)));
    return difference(before.copy(patch), after.copy(patch)) < 400;
}

Backend::Backend(QObject *parent) : QObject(parent), settings("glide", "glide") {
    for (auto it = defaults.cbegin(); it != defaults.cend(); ++it) {
        auto value = settings.value(it.key(), it.value());
        prefs[it.key()] = value.convert(it.value().metaType()) ? value : it.value();
    }
    if (prefs["mode"].toInt() < 0 || prefs["mode"].toInt() > 2)
        prefs["mode"] = 1;
    if (!QList<int>{800, 1024, 1280}.contains(prefs["size"].toInt()))
        prefs["size"] = 1024;
    if (prefs["liveMode"].toInt() < 0 || prefs["liveMode"].toInt() > 2)
        prefs["liveMode"] = 1;
    if (prefs["liveEngine"].toInt() < 0 || prefs["liveEngine"].toInt() > Planner::SolFast)
        prefs["liveEngine"] = 0;
    planner.setEngine(prefs["liveEngine"].toInt());
    for (const auto key : {"hideAfter", "speechPause"})
        if (prefs[key].toInt() < 0 || prefs[key].toInt() > 2)
            prefs[key] = defaults[key];
    listener.setPause(prefs["speechPause"].toInt());
    if (prefs["scope"].toInt() != 1)
        prefs["scope"] = 0;
    if (prefs["textSize"].toInt() < 0 || prefs["textSize"].toInt() > 2)
        prefs["textSize"] = 1;
    aliases = settings.value("launchers").toMap();
    shortcutReader.setStandardErrorFile(QProcess::nullDevice());
    connect(&shortcutReader, &QProcess::finished, this, [this](int code, QProcess::ExitStatus) {
        auto list = QJsonDocument::fromJson(shortcutReader.readAllStandardOutput());
        if (!code && list.isArray() && phase == "idle")
            readBindings(list.array());
    });
    initLive();
    windowReset = settings.value("reset", 0).toLongLong();
    spentSeconds = settings.value("active", 0).toInt();
    average = settings.value("average", 2200).toDouble();
    connect(&planner, &Planner::meterChanged, this, &Backend::changed);
    connect(&planner, &Planner::limitsChanged, this, [this] {
        if (live && (initialUsage < 0 || windowReset != planner.reset))
            initialUsage = planner.used;
        if (windowReset != planner.reset) {
            windowReset = planner.reset;
            spentSeconds = 0;
            settings.setValue("reset", windowReset);
            settings.setValue("active", 0);
        }
        emit changed();
        if (phase == "budget") {
            if (live)
                liveAsk();
            else
                check();
        }
    });
    connect(&planner, &Planner::usage, this, [this](int input, int cached, int output) {
        tokens += input + output;
        double cost = input - 0.95 * cached + 5 * output;
        if (cost > 0)
            average = .7 * average + .3 * cost;
        settings.setValue("average", average);
        emit changed();
    });
    connect(&planner, &Planner::result, this, &Backend::plan);
    connect(&planner, &Planner::failed, this, [this](QString msg) {
        if (live && phase != "budget" && phase != "thinking")
            return;
        if (phase == "budget" || phase == "thinking")
            finish(msg);
        else if (phase == "idle")
            set("idle", msg);
    });
}
Backend::~Backend() {
    blockSignals(true);
    if (shortcutReader.state() != QProcess::NotRunning) {
        shortcutReader.disconnect(this);
        shortcutReader.kill();
        shortcutReader.waitForFinished(500);
    }
    stop();
}
void Backend::start() {
    warmSpeech();
    if (prefs["mode"].toInt() != 0)
        prepareKeyboard();
    refresh();
}
void Backend::refresh() {
    if (phase == "idle") {
        refreshShortcuts();
        planner.refresh();
    }
}
void Backend::setOption(QString key, QVariant value) {
    if (!defaults.contains(key) || phase != "idle" ||
        (live && key != "liveMode" && key != "liveEngine" && key != "scope" && key != "captions" &&
         key != "textSize" && key != "top" && key != "hideAfter" && key != "speechPause"))
        return;
    if (key == "custom")
        value = value.toString().left(600);
    else if (key == "autoVoice" || key == "top" || key == "captions")
        value = value.toBool();
    else if (key == "size") {
        if (!QList<int>{800, 1024, 1280}.contains(value.toInt()))
            return;
    } else if (key == "reserve") {
        if (value.toInt() < 5 || value.toInt() > 40)
            return;
    } else if (key == "target") {
        if (value.toInt() < 90 || value.toInt() > 120)
            return;
    } else if (value.toInt() < 0 || value.toInt() > (key == "liveEngine" ? int(Planner::SolFast) : 2))
        return;
    if (key == "scope" && value.toInt() > 1)
        return;
    if ((key == "scope" || key == "liveMode") && prefs[key] != value)
        forgetSessionText();
    if (key == "speechPause")
        listener.setPause(value.toInt());
    if (key == "liveEngine")
        planner.setEngine(value.toInt());
    prefs[key] = value;
    settings.setValue(key, value);
    emit changed();
}
int Backend::elapsed() const {
    return spentSeconds + (active.isValid() ? int(active.elapsed() / 1000) : 0);
}
int Backend::pace() const {
    return Planner::interval(prefs["target"].toInt(), average,
                             100 - qMax(0, planner.used) - prefs["reserve"].toInt(), elapsed());
}
QString Backend::meter() const {
    if (planner.used < 0)
        return tr("Local shortcuts");
    return tr("%1% left · 5h").arg(100 - planner.used);
}
QString Backend::liveMeter() const {
    if (!live || !session.isValid() || initialUsage < 0 || planner.used < initialUsage ||
        planner.reset != windowReset)
        return meter();
    return tr("%1 min · %2% used · %3% left in 5h")
        .arg(session.elapsed() / 60000)
        .arg(planner.used - initialUsage)
        .arg(100 - planner.used);
}
QString Backend::stats() const {
    auto time = windowReset ? QDateTime::fromSecsSinceEpoch(windowReset).toString("hh:mm") : QString("—");
    return tr("Reset %1   ·   Weekly %2   ·   %3 tokens   ·   %4 s/step")
               .arg(time, planner.weekly < 0 ? "—" : QString::number(100 - planner.weekly) + "%",
                    QString::number(tokens), QString::number(pace())) +
           "\n" + tr("%1 min active this window").arg(elapsed() / 60);
}
bool Backend::editing() const {
    // Releasing the exclusive layer makes Hyprland restore the previous client,
    // which can live on a hidden special workspace. Observing needs no handoff.
    if (live)
        return panel;
    return phase != "acting" || action.name == "point";
}
void Backend::set(QString state, QString message, QString subtitle) {
    // Time spent waiting for permission doesn't count toward active runtime.
    if (state == "review" || state == "share")
        pauseClock();
    phase = state;
    status = message;
    detail = subtitle;
    emit changed();
}
void Backend::later(int ms, Job job) {
    QTimer::singleShot(ms, this, [this, epoch = generation, job] {
        if (epoch == generation)
            job();
    });
}
void Backend::pauseClock() {
    if (active.isValid()) {
        spentSeconds = elapsed();
        active.invalidate();
        settings.setValue("active", spentSeconds);
    }
}
void Backend::finish(QString message, QString info) {
    // An early view is optional. If it becomes unavailable, retry at the
    // end of speech without dropping the utterance or turning off the mic.
    if (live && phase == "hearing" && earlyCapture) {
        resetTurn();
        emit changed();
        return;
    }
    if (live) {
        if (!message.isEmpty())
            reply = info.isEmpty() ? message : message + "  " + info;
        if (local && action.name != "type" && action.name != "find" && action.name != "search")
            note(reply);
        rememberExchange();
    }
    resetTurn();
    set("idle", message, info);
    if (live)
        scheduleHide();
}
void Backend::resetTurn() {
    generation++;
    if (process) {
        process->disconnect(this);
        process->kill();
        process->deleteLater();
        process = nullptr;
    }
    pauseClock();
    approvedFrame = false;
    desktop = false;
    restoreOverlay();
    earlyCapture = false;
    frame = {};
    preview.clear();
    history.clear();
    shared.clear();
    target.clear();
    goal.clear();
    spoken = {};
    priorNavigation.clear();
    revisingAnswer = false;
    intentStage = IntentStage::Fresh;
    completedInputs = 0;
    groupSize = 1;
    cadence.invalidate();
    action = {};
    local = false;
    following = false;
    lastInput = false;
    settle.invalidate();
    unchanged = 0;
    watching = false;
    watchedFrame = {};
    watchedProbe = {};
    watchedGoal.clear();
}
void Backend::interrupt() {
    const QString draft = goal;
    stop();
    if (!draft.isEmpty())
        emit dictated(draft);
}
void Backend::stop() {
    navigation.clear();
    pointerReference = {};
    lastAnswer = {};
    hideTimer.stop();
    recent.clear();
    briefReply = false;
    rememberedAt.invalidate();
    rememberedPhrase.clear();
    listener.stop();
    if (live) {
        cleared = live = panel = muted = paused = false;
        guard.stop();
        if (lockCheck.state() != QProcess::NotRunning) {
            lockCheck.kill();
            lockCheck.waitForFinished(200);
        }
        reply.clear();
        transcript.clear();
        conversation = {};
        level = 0;
    }
    planner.cancel();
    finish(tr("Stopped"));
}

void Backend::run(QString program, QStringList args, Output callback, QByteArray input, int limit) {
    auto *p = new QProcess(this);
    process = p;
    p->setStandardErrorFile(QProcess::nullDevice());
    connect(p, &QProcess::errorOccurred, this, [this, program](auto e) {
        if (e == QProcess::FailedToStart)
            finish(tr("Cannot start %1.").arg(program));
    });
    connect(p, &QProcess::finished, this, [this, p, program, callback](int code, QProcess::ExitStatus exit) {
        process = nullptr;
        p->deleteLater();
        if (program == "pw-record" && phase == "speech") {
            transcribe(p->readAllStandardOutput());
            return;
        }
        if (code || exit != QProcess::NormalExit) {
            finish(tr("%1 failed. Check permissions and try again.").arg(program));
            return;
        }
        callback(p->readAllStandardOutput());
    });
    QTimer::singleShot(limit, p, [this, p, program] {
        if (process == p)
            finish(tr("%1 timed out.").arg(program));
    });
    p->start(program, args);
    if (!input.isEmpty())
        p->write(input);
    p->closeWriteChannel();
}

void Backend::mic() {
    if (phase == "recording" && process) {
        set("speech", tr("Transcribing locally…"));
        process->terminate();
        return;
    }
    if (phase != "idle" || process)
        stop();
    set("recording", tr("Listening · tap to finish"));
    run(
        "pw-record", {"--raw", "--rate=16000", "--channels=1", "--format=s16", "--sample-count=960000", "-"},
        [this](QByteArray bytes) { transcribe(bytes); }, {}, 65000);
}
void Backend::transcribe(QByteArray pcm) {
    if (pcm.size() < 9000) {
        finish(tr("No speech detected."));
        return;
    }
    set("speech", tr("Transcribing locally…"));
    listener.transcribe(std::move(pcm));
}

bool Backend::startNavigation() {
    if (live && spoken.again) {
        if (!rememberedAt.isValid() || rememberedAt.elapsed() > 60000) {
            finish(tr("What would you like me to repeat?"));
            return true;
        }
        const auto nextInput = spoken.followUp(remembered);
        if (nextInput.name.isEmpty())
            finish(tr("Which way should I move?"));
        else
            startDirect(nextInput);
        return true;
    }
    // Keep literal payloads untouched, even when the words look like commands.
    auto input = live ? liveShortcut(goal) : liveNavigation(goal);
    if (live && input.name.isEmpty())
        input = spoken.direct();
    if (input.name.isEmpty())
        return false;
    startDirect(input);
    return true;
}
void Backend::startDirect(Action input, bool checked) {
    // Local navigation targets the active window, even without an image.
    action = input;
    local = true;
    foreground(
        [this] {
            if (spoken.again &&
                (target != rememberedTarget || targetPid != rememberedPid || app != rememberedApp)) {
                rememberedAt.invalidate();
                finish(tr("The previous action was in another window."));
                return;
            }
            if (action.name == "close" && action.chord(apps).isEmpty()) {
                finish(tr("No close-window shortcut is configured."));
                return;
            }
            if (action.name == "scroll" && app.contains("tiktok.com", Qt::CaseInsensitive))
                action = {"key", action.value.toInt() < 0 ? "Up" : "Down", {}, {}, false, action.repetitions};
            const bool browserKey =
                action.value == "Ctrl+w" || action.value == "Ctrl+Shift+w" || action.value == "Ctrl+r";
            if (terminalWindow(app) && (action.name == "type" || action.name == "find" || action.name == "key" ||
                                        action.name == "pointer")) {
                finish(tr("Glide can scroll here, but can’t enter terminal commands."));
                return;
            }
            if (((action.name == "key" && browserKey) || action.name == "find") && !browserWindow(app)) {
                finish(tr("Focus a browser tab to use that shortcut."));
                return;
            }
            if (action.name == "pointer") {
                cursor([this](QPoint pos) {
                    if (spoken.again && (pos - rememberedCursor).manhattanLength() > 5) {
                        finish(tr("Pointer moved. Stopped."));
                        return;
                    }
                    initialCursor = pos;
                    propose();
                });
            } else
                propose();
        },
        !checked && frame.isNull());
}

void Backend::submit(QString text) {
    if (isClearRequest(text)) {
        clearText();
        return;
    }
    if (live || phase != "idle" || text.trimmed().isEmpty())
        return;
    finish({});
    goal = text.trimmed().left(2000);
    steps = 0;
    set("starting", tr("Reading shortcuts…"));
    // Wait for the activation chord to be released before emitting any input.
    later(180, [this] {
        run("hyprctl", {"-j", "binds"}, [this](QByteArray data) {
            readBindings(QJsonDocument::fromJson(data).array());
            if (tryBinding() || (prefs["mode"].toInt() != 0 && startNavigation()))
                return;
            if (apps.isEmpty()) {
                finish(tr("No Omarchy shortcuts found."));
                return;
            }
            active.start();
            set("budget", tr("Checking allowance…"));
            planner.refresh();
        });
    });
}
void Backend::check() {
    if (!planner.available || planner.used >= 100 - prefs["reserve"].toInt() || planner.weekly >= 99) {
        finish(tr("Usage paused. Check your Codex allowance or reserve."));
        return;
    }
    if (steps >= 15) {
        finish(tr("Paused after 15 steps."), tr("Check your window before continuing."));
        return;
    }
    int ms = request.isValid() ? pace() * 1000 - int(request.elapsed()) : 0;
    if (approvedFrame && ms <= 100) {
        approvedFrame = false;
        foreground([this] { send(); });
        return;
    }
    if (ms > 100) {
        set("waiting", tr("Next step in %1 s").arg((ms + 999) / 1000), goal);
        later(qMin(1000, ms), [this, ms] {
            // A long wait may have crossed a reset, or another client may have used the budget.
            if (ms <= 1100 || (ms > 15000 && (ms / 1000) % 15 == 0)) {
                set("budget", tr("Checking allowance…"));
                planner.refresh();
            } else
                check();
        });
    } else
        observe();
}

void Backend::foreground(Job callback, bool initial, int retries) {
    run("hyprctl", {"-j", "activewindow"}, [this, callback, initial, retries](QByteArray data) {
        const auto document = QJsonDocument::fromJson(data);
        if (!document.isObject() && !data.trimmed().isEmpty() && data.trimmed() != "null" &&
            data.trimmed() != "[]") {
            finish(tr("Cannot read Hyprland window information."));
            return;
        }
        run("hyprctl", {"-j", "monitors"},
            [this, callback, initial, retries, window = document.object()](QByteArray bytes) {
                const auto focus = Focus::resolve(window, QJsonDocument::fromJson(bytes).array());
                if (focus.kind == Focus::Locked) {
                    if (live) {
                        locked();
                        return;
                    }
                    finish(tr("Screen locked."));
                    return;
                }
                if (focus.kind == Focus::Unavailable) {
                    finish(tr("Keep the window on one visible monitor."));
                    return;
                }
                bool screen = focus.kind == Focus::Desktop;
                if (!live && screen && retries > 0 && (initial || !desktop)) {
                    // Allow time for Hyprland to hand focus back after editing or review.
                    later(100, [this, callback, initial, retries] { foreground(callback, initial, retries - 1); });
                    return;
                }
                if (screen && local && action.name != "open" && action.name != "shortcut" &&
                    action.name != "volume" && action.name != "search") {
                    finish(tr("Select a window to use that command."));
                    return;
                }
                static const QRegularExpression privateWindow(
                    "1password|bitwarden|keepass|pinentry|polkit|hyprlock|authenticator|password manager|private browsing|incognito",
                    QRegularExpression::CaseInsensitiveOption);
                if (privateWindow.match(focus.name + " " + focus.title).hasMatch()) {
                    finish(tr("Protected window. Take over manually."));
                    return;
                }
                if (initial) {
                    monitor = focus.monitor;
                    focusedRect = focus.bounds;
                    bounds = live && prefs["scope"].toInt() == 1 ? monitor : focusedRect;
                    target = focus.id;
                    targetPid = focus.pid;
                    app = focus.name;
                    desktop = screen;
                }
                if (target != focus.id || targetPid != focus.pid || focusedRect != focus.bounds ||
                    monitor != focus.monitor || app != focus.name || desktop != screen) {
                    finish(tr("Window changed. Stopped."));
                    return;
                }
                callback();
            });
    });
}
void Backend::observe() {
    set("seeing", tr("Checking the focused window…"));
    foreground(
        [this] {
            capture([this](QImage image) {
                frame = image;
                foreground([this] {
                    if (desktop || shared != target || sharedPid != targetPid) {
                        preview = thumbnail(false);
                        if (desktop) {
                            set("share", tr("Share one full-screen image with Astra?"),
                                tr("No app is focused. This preview includes everything visible on %1.").arg(app));
                        } else {
                            set("share", tr("Share this window with Astra?"),
                                tr("%1 · Visible pixels here and updated views during this task, including overlays.")
                                    .arg(app));
                        }
                    } else
                        send();
                });
            });
        },
        true);
}
void Backend::withoutOverlay(Job job) {
    // Wait for both the clear button's input region and the bubbles to leave
    // the surface. A previous turn may still have a render callback queued.
    const auto ticket = ++overlayTicket;
    transparent = true;
    emit changed();
    emit afterFrame([this, ticket, job] {
        if (ticket == overlayTicket) {
            ++overlayTicket;
            job();
        }
    });
    later(650, [this, ticket] {
        if (ticket == overlayTicket)
            finish(tr("Screen capture failed."));
    });
}
void Backend::restoreOverlay() {
    ++overlayTicket;
    if (!transparent)
        return;
    transparent = false;
    if (live && phase == "acting" && !panel && !cleared)
        refreshPointerFocus();
}
void Backend::refreshPointerFocus() {
    // A stationary pointer can keep targeting the old input region after it
    // changes. Re-evaluate the current position once the new mask is visible.
    emit afterFrame([this, ticket = overlayTicket] {
        if (ticket == overlayTicket && live && !panel && !transparent &&
            cursorRefresh.state() == QProcess::NotRunning)
            cursorRefresh.start(
                "hyprctl",
                {"dispatch", "hl.dsp.cursor.move({x=hl.get_cursor_pos().x,y=hl.get_cursor_pos().y})"});
    });
}
void Backend::capture(std::function<void(QImage)> callback) {
    // During pointer validation keep the layer out of the way until the
    // complete gesture (including a second click) has reached the app.
    if (transparent) {
        readPixels(callback);
        return;
    }
    auto grab = [this, callback] {
        readPixels([this, callback](QImage image) {
            transparent = false;
            emit changed();
            callback(image);
        });
    };
    if (live)
        withoutOverlay(grab);
    else {
        transparent = true;
        emit changed();
        later(105, grab);
    }
}
void Backend::readPixels(std::function<void(QImage)> callback) {
    QString rect = QString("%1,%2 %3x%4").arg(bounds.x()).arg(bounds.y()).arg(bounds.width()).arg(bounds.height());
    run("grim", {"-g", rect, "-s", "1", "-t", "ppm", "-"}, [this, callback](QByteArray bytes) {
        QImage image = QImage::fromData(bytes, "PPM");
        if (image.isNull()) {
            finish(tr("Screen capture failed."));
            return;
        }
        int size = prefs["size"].toInt();
        if (qMax(image.width(), image.height()) > size)
            image = image.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        callback(image);
    });
}
QString Backend::thumbnail(bool marker) const {
    if (frame.isNull())
        return {};
    auto copy = frame.scaled(470, 205, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (marker) {
        QPainter p(&copy);
        p.setRenderHint(QPainter::Antialiasing);
        QPointF center(action.pos.x() * copy.width() / double(frame.width()),
                       action.pos.y() * copy.height() / double(frame.height()));
        p.setPen(QPen(Qt::black, 5));
        p.drawEllipse(center, 10, 10);
        p.setPen(QPen(QColor("#ffdb4e"), 3));
        p.drawEllipse(center, 10, 10);
    }
    return "data:image/jpeg;base64," + QString::fromLatin1(jpeg(copy).toBase64());
}
void Backend::cursor(std::function<void(QPoint)> callback) {
    run("hyprctl", {"-j", "cursorpos"}, [this, callback](QByteArray bytes) {
        auto pos = QJsonDocument::fromJson(bytes).object();
        if (!pos.contains("x") || !pos.contains("y")) {
            finish(tr("Cannot read the pointer."));
            return;
        }
        callback({pos["x"].toInt(), pos["y"].toInt()});
    });
}
void Backend::send() {
    preview.clear();
    set("thinking", tr("Thinking…"), goal);
    if (live && frame.isNull()) {
        QJsonObject context{{"goal", goal}, {"preferences", prefs["custom"].toString()}};
        if (revisingAnswer)
            context["answerToRevise"] = lastAnswer;
        else if (!planner.continuing(true))
            context["conversation"] = conversation;
        planner.ask(QString::fromUtf8(QJsonDocument(context).toJson(QJsonDocument::Compact)), {}, true,
                    revisingAnswer ? "revision" : "");
        return;
    }
    cursor([this](QPoint pos) {
        initialCursor = pos;
        QJsonObject context{{"goal", goal},
                            {"preferences", prefs["custom"].toString()},
                            {"guide", prefs["mode"].toInt() == 0},
                            {"width", frame.width()},
                            {"height", frame.height()},
                            {"app", desktop ? "Desktop without focused window" : app},
                            {"desktop", desktop},
                            {"previous", QJsonArray::fromStringList(history)},
                            {"open", QJsonArray::fromStringList(namedLaunchers(goal, keys, apps).keys())},
                            {"keys", QJsonArray::fromStringList(allowedKeys())}};
        const auto scope =
            target + "/" + QString::number(targetPid) + "/" + app + (following ? "/watch" : "/direct");
        if (live) {
            context["conversation"] =
                history.isEmpty() || !planner.continuing(false, scope) ? conversation : QJsonArray{};
            context["guide"] = !control() || following || nonCommand(goal);
            context["following"] = following;
            if (!following && history.isEmpty() && !desktop)
                addReferences(context);
            if (spoken.scheduled) {
                context["repeat"] = QJsonObject{
                    {"count", spoken.count}, {"intervalMs", spoken.intervalMs}, {"operation", spoken.command}};
            }
        }
        steps++;
        request.start();
        planner.ask(QString::fromUtf8(QJsonDocument(context).toJson(QJsonDocument::Compact)), jpeg(frame), live,
                    scope);
    });
}
void Backend::plan(QJsonObject obj) {
    if (phase != "thinking")
        return;
    if (live && (intentStage == IntentStage::Reading || intentStage == IntentStage::CheckingClose)) {
        intentResult(obj["intent"].toString());
        return;
    }
    action = Action::parse(obj);
    lastInput = live && obj["final"].toBool() && action.name != "wait";
    if (live && action.name == "done") {
        liveResult(obj);
        return;
    }
    if (live && nonCommand(goal)) {
        finish(tr("Which control do you mean?"));
        return;
    }
    if (live && (following || !control() || frame.isNull())) {
        finish(tr("Desktop actions need Live Control and screen sharing."));
        return;
    }
    if (live && terminalWindow(app) && action.name != "point" && action.name != "open" && action.name != "scroll" &&
        action.name != "wait") {
        finish(tr("Glide can scroll here, but can’t enter terminal commands."));
        return;
    }
    if (live && (action.name == "close" || (action.name == "key" && action.value == "Ctrl+w"))) {
        if (requestsTabClose(goal) && browserWindow(app)) {
            if (history.contains("Ctrl+w")) {
                finish(tr("Repeated action stopped."));
                return;
            }
            action = {"key", "Ctrl+w", {}, {}, false};
        } else if (action.name == "close" && requestsWindowClose(goal, app)) {
            action.review = false;
        } else {
            if (intentStage == IntentStage::Fresh && history.isEmpty() && !nonCommand(goal))
                interpretIntent(true);
            else
                finish(tr("Which tab or window do you mean?"));
            return;
        }
    }
    if (live && action.review && !action.navigation() && action.name != "point" && action.name != "wait" &&
        action.name != "open") {
        finish(tr("This step needs manual review.") + " " + action.message);
        return;
    }
    if (desktop) {
        if (!QStringList{"open", "point", "click", "done"}.contains(action.name)) {
            finish(tr("Open or select an app before typing or using shortcuts."));
            return;
        }
        if (!live && action.name == "click")
            action.review = true;
    }
    if ((action.name == "open" && !namedLaunchers(goal, keys, apps).contains(action.value)) ||
        (!live && action.name == "fill") ||
        !action.valid(frame.size(), apps, !live && prefs["mode"].toInt() == 0)) {
        finish(tr("Unsupported action blocked."), action.name);
        return;
    }
    if (action.name == "done") {
        finish(action.message);
        return;
    }
    if (live && action.chord(apps).isEmpty() && action.name != "wait" && action.name != "type") {
        QPoint pos = bounds.topLeft() + QPoint(action.pos.x() * bounds.width() / frame.width(),
                                               action.pos.y() * bounds.height() / frame.height());
        if (!focusedRect.contains(pos) || desktop) {
            finish(tr("The target is outside the focused window."));
            return;
        }
    }
    if (action.name == "wait") {
        next();
        return;
    }
    if (live && history.size() >= 5 && history[0] == history[2] && history[2] == history[4] &&
        history[1] == history[3] && history[3] == action.describe(apps)) {
        finish(tr("Repeated action stopped."));
        return;
    }
    if (history.size() >= 2 && history.last() == action.describe(apps) &&
        history.at(history.size() - 2) == history.last()) {
        finish(tr("Repeated action stopped."));
        return;
    }
    if (live && (action.navigation() || !action.chord(apps).isEmpty())) {
        propose();
        return;
    }
    cursor([this](QPoint pos) {
        if ((pos - initialCursor).manhattanLength() > 16) {
            finish(tr("Pointer moved. Stopped."));
            return;
        }
        propose();
    });
}
void Backend::propose() {
    bool hasPoint = action.chord(apps).isEmpty() && action.name != "type";
    if (!live && action.confirm(prefs["mode"].toInt())) {
        preview = thumbnail(hasPoint);
        set("review", action.message.isEmpty() ? tr("Confirm action") : action.message,
            app + "  ·  " + action.describe(apps));
    } else
        execute();
}
void Backend::approve() {
    if ((phase == "share" || phase == "review") && !local)
        active.start();
    if (phase == "share") {
        shared = target;
        sharedPid = targetPid;
        approvedFrame = true;
        set("budget", tr("Checking allowance…"));
        planner.refresh();
    } else if (phase == "review")
        execute();
}
void Backend::execute() {
    const bool countedTabs = action.name == "key" && action.value == "Ctrl+w" && browserWindow(app) &&
                             spoken.count <= 5 && action.repetitions == 1 &&
                             spoken.command.contains(QRegularExpression("\\btabs?\\b"));
    if (live && spoken.count > 1 && !canRepeat(action) && !countedTabs) {
        finish(tr("I can repeat navigation, clicks and volume changes. Which one did you mean?"));
        return;
    }
    if (!completedInputs)
        groupSize = action.repetitions;
    preview.clear();
    set("acting", action.message.isEmpty() ? action.describe(apps) : action.message, action.describe(apps));
    if (live && !local && !action.message.isEmpty() && !completedInputs) {
        reply = action.message;
        emit changed();
    }
    auto perform = [this] {
        foreground([this] {
            if (local || (live && (action.navigation() || (completedInputs && action.name == "key")))) {
                inject();
                return;
            }
            capture([this](QImage fresh) {
                bool pointer = action.chord(apps).isEmpty() && action.name != "type";
                // A video playing elsewhere is unrelated to a stable button.
                if (!similar(frame, fresh, pointer ? action.pos : QPoint(-1, -1), live && pointer)) {
                    finish(tr("Screen changed. Stopped."));
                    return;
                }
                foreground([this] { inject(); });
            });
        });
    };
    const bool pointer = local ? action.name == "pointer" || action.name == "scroll"
                               : action.chord(apps).isEmpty() && action.name != "type";
    if (live && pointer)
        withoutOverlay(perform);
    else
        later(live ? 0 : 230, perform);
}
void Backend::inject() {
    if (action.name == "open" || action.name == "shortcut" || action.name == "close") {
        sendBinding();
        return;
    }
    if (live && local && action.name == "search") {
        run("xdg-open", {action.value}, [this](auto) { next(); });
        return;
    }
    if (live && local && action.name == "volume") {
        const QString sink = "@DEFAULT_AUDIO_SINK@";
        const QStringList args = action.value.startsWith("5%")
                                     ? QStringList{"set-volume", "-l", "1", sink, action.value}
                                     : QStringList{"set-mute", sink, action.value};
        run("wpctl", args, [this](auto) { next(); });
        return;
    }
    if (live && local && action.name == "find") {
        if (!sendKey("Ctrl+f"))
            finish(tr("Wayland keyboard unavailable."));
        else
            later(85, [this] {
                foreground([this] { run("wtype", {"-"}, [this](auto) { next(); }, action.value.toUtf8()); });
            });
        return;
    }
    QString key = action.chord(apps);
    if (!key.isEmpty()) {
        if (!sendKey(key))
            finish(tr("Wayland keyboard unavailable."));
        else
            next();
        return;
    }
    if (action.name == "type") {
        run("wtype", {"-"}, [this](auto) { next(); }, action.value.toUtf8());
        return;
    }
    if (!live) {
        transparent = true;
        emit changed();
    }
    if (action.name != "point" && !pointerEvent("init")) {
        finish(tr("Wayland pointer unavailable."));
        return;
    }
    if (live && local && action.name == "pointer") {
        cursor([this](QPoint pos) {
            if (!focusedRect.contains(pos))
                finish(tr("The target is outside the focused window."));
            else if ((initialCursor - pos).manhattanLength() > 5)
                finish(tr("Pointer moved. Stopped."));
            else
                // Hyprland can retain pointer focus on Clear text until the
                // cursor is placed again, even after the surface is passive.
                movePointer(pos, pos, 1, 1);
        });
        return;
    }
    if ((local || live) && action.name == "scroll") {
        const QPoint to = local ? focusedRect.center()
                                : bounds.topLeft() + QPoint(action.pos.x() * bounds.width() / frame.width(),
                                                            action.pos.y() * bounds.height() / frame.height());
        cursor([this, to](QPoint from) {
            // Keep the current pane when the pointer is already over content.
            if (local && focusedRect.adjusted(0, 88, 0, -12).contains(from)) {
                if (pointerEvent("scroll", action.value.toInt()))
                    next();
                else
                    finish(tr("Wayland pointer unavailable."));
            } else
                movePointer(from, to, 1, 1);
        });
        return;
    }
    QPoint to = bounds.topLeft() + QPoint(action.pos.x() * bounds.width() / frame.width(),
                                          action.pos.y() * bounds.height() / frame.height());
    later(live ? 0 : 90, [this, to] {
        cursor([this, to](QPoint from) {
            const int speed = qBound(0, prefs["speed"].toInt(), 2);
            movePointer(from, to, 1, live ? QList<int>{7, 3, 1}.at(speed) : QList<int>{13, 7, 2}.at(speed));
        });
    });
}
void Backend::movePointer(QPoint from, QPoint to, int step, int count) {
    QPoint pos = from + (to - from) * (1 - std::pow(1 - double(step) / count, 2));
    run("hyprctl", {"dispatch", QString("hl.dsp.cursor.move({x=%1,y=%2})").arg(pos.x()).arg(pos.y())},
        [this, from, to, step, count, pos](QByteArray response) {
            if (response.trimmed() != "ok") {
                finish(tr("Wayland pointer unavailable."));
                return;
            }
            later(live ? 14 : 28, [this, from, to, step, count, pos] {
                cursor([this, from, to, step, count, pos](QPoint actual) {
                    if ((actual - pos).manhattanLength() > 5) {
                        finish(tr("Pointer moved. Stopped."));
                        return;
                    }
                    if (step < count) {
                        movePointer(from, to, step + 1, count);
                        return;
                    }
                    if (action.name == "point") {
                        if (live) {
                            rememberPointer();
                            note(action.message);
                        }
                        finish(action.message);
                        return;
                    }
                    foreground([this, to] {
                        const auto button = action.name == "pointer" ? action.value
                                            : action.name == "fill"  ? QString("click")
                                                                     : action.name;
                        if (!pointerEvent(button, action.value.toInt())) {
                            finish(tr("Wayland pointer unavailable."));
                            return;
                        }
                        if (action.name == "double" || action.name == "fill")
                            later(65, [this, to] {
                                foreground([this, to] {
                                    cursor([this, to](QPoint current) {
                                        if ((current - to).manhattanLength() > 5)
                                            finish(tr("Pointer moved. Stopped."));
                                        else if (action.name == "fill")
                                            run("wtype", {"-"}, [this](auto) { next(); }, action.value.toUtf8());
                                        else if (!pointerEvent("click"))
                                            finish(tr("Wayland pointer unavailable."));
                                        else
                                            next();
                                    });
                                });
                            });
                        else
                            next();
                    });
                });
            });
        });
}
void Backend::next() {
    if (live && !local && (action.name == "click" || action.name == "double" || action.name == "right"))
        rememberPointer();
    else if (live && action.name != "wait")
        pointerReference = {};
    if (continueSequence())
        return;
    if (live && (local || lastInput || action.name == "close"))
        briefReply = true;
    if (local) {
        QString shortcut = action.describe(apps);
        if (live && action.name == "scroll")
            finish(action.value.toInt() < 0 ? tr("Scrolled up") : tr("Scrolled down"));
        else if (live && (action.name == "type" || action.name == "volume" || action.name == "search" ||
                          action.name == "find" || action.name == "pointer"))
            finish(tr("Input sent"));
        else
            finish(tr("Shortcut sent"), shortcut);
        if (!live)
            emit dismiss();
        return;
    }
    if (live && (action.name == "close" || (action.name == "key" && action.value == "Ctrl+w"))) {
        // Never plan another close against the next window or newly exposed tab.
        finish(tr("Shortcut sent"), action.describe(apps));
        return;
    }
    if (lastInput) {
        note(tr("Input sent"));
        finish(tr("Input sent"));
        return;
    }
    history << action.describe(apps).left(200);
    while (history.size() > 5)
        history.removeFirst();
    restoreOverlay();
    set("settling", tr("Checking the result…"), history.last());
    if (live) {
        settle.start();
        later(action.name == "open" ? 145 : 65, [this] { liveAsk(); });
        return;
    }
    later(action.name == "open" ? 1600 : 550, [this] {
        set("budget", tr("Checking allowance…"));
        planner.refresh();
    });
}
