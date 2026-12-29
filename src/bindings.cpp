#include "bindings.h"
#include <QRegularExpression>

namespace {
QString chordText(int mask, QString key) {
    QStringList keys;
    if (mask & 64)
        keys << "Super";
    if (mask & 4)
        keys << "Ctrl";
    if (mask & 8)
        keys << "Alt";
    if (mask & 1)
        keys << "Shift";
    keys << key;
    return keys.join('+');
}
QString physicalKey(const QJsonObject &binding) {
    const auto key = binding["key"].toString();
    const int mask = binding["modmask"].toInt();
    if (mask & ~77 || !binding["submap"].toString().isEmpty() || binding["mouse"].toBool())
        return {};
    auto sym = keyboardSymbol(key, binding["keycode"].toInt());
    if (sym.isEmpty() || (!mask && sym.size() == 1))
        return {};
    return chordText(mask, sym);
}
bool special(const QJsonObject &b) {
    return b["release"].toBool() || b["longPress"].toBool() || b["catch_all"].toBool() ||
           b["non_consuming"].toBool();
}
bool manualOnly(const QString &name, const QString &dispatcher) {
    static const QRegularExpression restricted(
        R"(\b(?:shutdown|shut down|power off|reboot|restart system|log ?out|suspend|hibernate|close all|kill all|delete|wipe|clear reminders|passwords?|unlock|toggle locking|disable security)\b)",
        QRegularExpression::CaseInsensitiveOption);
    return name.isEmpty() || name.size() > 100 || restricted.match(name).hasMatch() ||
           dispatcher.contains("exit", Qt::CaseInsensitive) || dispatcher.contains("submap", Qt::CaseInsensitive);
}

bool launcher(const QString &dispatcher) {
    return dispatcher == "exec" || dispatcher == "exec-once" || dispatcher == "HL.Dispatcher(exec_cmd)" ||
           dispatcher.startsWith("function:");
}
bool windowClose(const QString &dispatcher) {
    return dispatcher == "killactive" || dispatcher == "closewindow" || dispatcher == "HL.Dispatcher(close)";
}
int preference(const QString &chord) {
    const auto key = chord.section('+', -1);
    return (chord.startsWith("Super+") ? 4 : 0) + (key.size() == 1 ? 2 : 0) + (key.startsWith("XF86") ? 0 : 1);
}
} // namespace

QString bindingChord(const QJsonObject &binding) {
    return special(binding) ? QString() : physicalKey(binding);
}

DesktopBindings discoverBindings(const QJsonArray &list) {
    DesktopBindings result;
    QMap<QString, int> counts;
    auto helper = [](const QJsonObject &b) {
        const auto d = b["dispatcher"].toString();
        return d == "HL.Dispatcher(bring_to_top)" || d == "HL.Dispatcher(alter_zorder)";
    };
    // Omarchy intentionally pairs Alt+Tab with a stacking helper. Other
    // conflicting keys cannot be replayed as a single unambiguous action.
    for (const auto &item : list) {
        auto b = item.toObject();
        if (!helper(b))
            ++counts[physicalKey(b)];
    }
    for (const auto &item : list) {
        auto b = item.toObject();
        const auto chord = bindingChord(b);
        auto name = b["description"].toString().simplified();
        auto dispatcher = b["dispatcher"].toString();
        if (name.startsWith("Glide:", Qt::CaseInsensitive)) {
            if (name == "Glide: show or interrupt")
                result.interfaceKey = chord;
            if (name == "Glide: start or end live session" || name == "Glide: toggle microphone")
                result.liveKey = chord;
            if (name == "Glide: stop and hide")
                result.stopKey = chord;
            continue;
        }
        if (helper(b) && counts.value(chord) > 0)
            continue;
        const bool closes = windowClose(dispatcher);
        if (chord.isEmpty() || counts.value(chord) > 1 || manualOnly(name, dispatcher) ||
            chord.endsWith("XF86PowerOff") || (name.compare("Close window", Qt::CaseInsensitive) == 0 && !closes)) {
            auto key = b["key"].toString();
            if (key.startsWith("switch:") && name.isEmpty())
                continue;
            if (key.isEmpty())
                key = "code:" + QString::number(b["keycode"].toInt());
            if (name.isEmpty())
                name = "—";
            auto display = chord.isEmpty() ? chordText(b["modmask"].toInt(), key) : chord;
            if (!b["submap"].toString().isEmpty())
                display.prepend(b["submap"].toString().simplified() + " / ");
            result.manual << name + '\t' + display;
            continue;
        }
        result.chords.insert(chord, name);
        if (!result.names.contains(name) || preference(chord) >= preference(result.names.value(name)))
            result.names.insert(name, chord);
        if (closes)
            result.names["Close window"] = chord;
        else if (launcher(dispatcher))
            result.launchers.insert(chord);
    }
    result.manual.sort(Qt::CaseInsensitive);
    return result;
}

// Compare spoken names without relying on ASR spacing, punctuation or case.
// Ambiguous simplified forms are never chosen by substring or edit distance.
QString spokenKey(QString name) {
    static const QRegularExpression separators(R"([^\p{L}\p{M}\p{N}+#]+)");
    return name.normalized(QString::NormalizationForm_KC).toCaseFolded().remove(separators);
}

namespace {
QString exactName(const QString &phrase, const Bindings &names) {
    if (phrase.isEmpty())
        return {};
    const auto folded = spokenKey(phrase);
    QString found;
    bool collision = false;
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        if (it.key().compare(phrase, Qt::CaseInsensitive) == 0)
            return it.key();
        if (!folded.isEmpty() && spokenKey(it.key()) == folded) {
            collision |= !found.isEmpty() && names.value(found) != it.value();
            found = it.key();
        }
    }
    return collision ? QString() : found;
}

QString matchName(QString phrase, const Bindings &names) {
    QString match = exactName(phrase, names);
    if (!match.isEmpty())
        return match;
    static const QRegularExpression number(R"(\b(one|two|three|four|five|six|seven|eight|nine|ten)$)");
    const auto digit = number.match(phrase);
    if (digit.hasMatch()) {
        const QStringList words{"one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten"};
        phrase.replace(digit.capturedStart(), digit.capturedLength(),
                       QString::number(1 + words.indexOf(digit.captured())));
    }
    static const QRegularExpression workspace(
        R"(^(?:(?:switch|go|move|jump) to )?(?:the )?(?:work ?space|desktop) (?:number )?(\d+)$)");
    static const QRegularExpression move(
        R"(^move (?:(?:the|this|my|current) )?(?:window|app|it) (silently )?to (?:work ?space|desktop) (\d+)$)");
    static const QRegularExpression focus(
        R"(^(?:focus|switch to|go to) (?:on )?(?:the )?(left|right|above|below|next|previous) window$)");
    if (auto m = workspace.match(phrase); m.hasMatch())
        phrase = "switch to workspace " + m.captured(1);
    else if (auto m = move.match(phrase); m.hasMatch())
        phrase = "move window " + m.captured(1) + "to workspace " + m.captured(2);
    else if (auto m = focus.match(phrase); m.hasMatch())
        phrase = "focus on " + m.captured(1) + " window";
    static const Bindings aliases{{"files", "file manager"},
                                  {"gpt", "chatgpt"},
                                  {"g p t", "chatgpt"},
                                  {"file explorer", "file manager"},
                                  {"chrome", "browser"},
                                  {"private browser", "browser (private)"},
                                  {"shortcuts", "keybindings"},
                                  {"keyboard shortcuts", "keybindings"},
                                  {"keyboard shortcut menu", "keybindings"},
                                  {"float this window", "toggle window floating/tiling"},
                                  {"toggle floating", "toggle window floating/tiling"},
                                  {"full screen this window", "full screen"},
                                  {"fullscreen this window", "full screen"},
                                  {"turn the brightness up", "brightness up"},
                                  {"turn the brightness down", "brightness down"},
                                  {"next desktop", "next workspace"},
                                  {"previous desktop", "previous workspace"},
                                  {"go to the next workspace", "next workspace"},
                                  {"go to the previous workspace", "previous workspace"},
                                  {"maps", "google maps"},
                                  {"tick tock", "tiktok"},
                                  {"anker", "ankergames launcher"},
                                  {"calc", "calculator"},
                                  {"btop", "activity"},
                                  {"file manager here", "file manager (cwd)"},
                                  {"minimize", "minimize window to the dock"},
                                  {"minimize this window", "minimize window to the dock"},
                                  {"minimize window", "minimize window to the dock"},
                                  {"go full screen", "full screen"},
                                  {"toggle fullscreen", "full screen"},
                                  {"toggle full screen", "full screen"},
                                  {"next window", "focus on next window"},
                                  {"previous window", "focus on previous window"},
                                  {"next monitor", "focus on next monitor"},
                                  {"previous monitor", "focus on previous monitor"},
                                  {"focus left", "focus on left window"},
                                  {"focus right", "focus on right window"},
                                  {"focus up", "focus on above window"},
                                  {"focus down", "focus on below window"},
                                  {"take a screenshot", "screenshot"},
                                  {"take a screen shot", "screenshot"},
                                  {"app launcher", "apps"},
                                  {"clipboard history", "clipboard manager"},
                                  {"floating window", "toggle window floating/tiling"},
                                  {"copy", "universal copy"},
                                  {"paste", "universal paste"},
                                  {"cut", "universal cut"}};
    phrase = aliases.value(phrase, phrase);
    match = exactName(phrase, names);
    if (!match.isEmpty())
        return match;
    // "Freefall (Skydive)", "Parakeet: toggle dictation", "Notes Launcher".
    static const QRegularExpression parts(R"(^(.+?)\s*(?:\(([^()]+)\)|:\s*.+|\s+(?:launcher|ide|tui|menu))$)",
                                          QRegularExpression::CaseInsensitiveOption);
    const auto wanted = spokenKey(phrase);
    if (wanted.isEmpty())
        return {};
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        const auto group = parts.match(it.key());
        if (!group.hasMatch() || (spokenKey(group.captured(1)) != wanted && spokenKey(group.captured(2)) != wanted))
            continue;
        if (!match.isEmpty() && names.value(match) != it.value())
            return {};
        match = it.key();
    }
    return match;
}

QString spokenChord(QString phrase) {
    phrase.replace('+', ' ');
    phrase.replace(" plus ", " ");
    phrase.replace("windows key", "super");
    phrase.replace("control", "ctrl");
    phrase.replace("page up", "page_up");
    phrase.replace("page down", "page_down");
    phrase.replace("back tick", "grave");
    auto tokens = phrase.simplified().split(' ', Qt::SkipEmptyParts);
    int mask = 0;
    static const QMap<QString, int> mods{{"shift", 1},  {"alt", 8},   {"ctrl", 4},
                                         {"super", 64}, {"meta", 64}, {"win", 64}};
    while (!tokens.isEmpty() && mods.contains(tokens.first()))
        mask |= mods.value(tokens.takeFirst());
    if (tokens.size() != 1)
        return {};
    static const Bindings keys{{"enter", "Return"}, {"esc", "Escape"},  {"backtick", "grave"}, {"tick", "grave"},
                               {"one", "1"},        {"two", "2"},       {"three", "3"},        {"four", "4"},
                               {"five", "5"},       {"six", "6"},       {"seven", "7"},        {"eight", "8"},
                               {"nine", "9"},       {"zero", "0"},      {"slash", "slash"},    {"dot", "period"},
                               {"dash", "minus"},   {"equals", "equal"}};
    auto key = keyboardSymbol(keys.value(tokens.first(), tokens.first()));
    return key.isEmpty() ? QString() : chordText(mask, key);
}
} // namespace

static QRegularExpressionMatch lookup(const QString &phrase) {
    static const QRegularExpression query(
        R"(^(?:what is|what['’]?s|show me|tell me) (?:the |my )?(?:keyboard )?(?:shortcut|key ?binding|hot ?key) (?:to|for) (?:opening )?(.+)$)");
    return query.match(phrase);
}
bool bindingQuestion(const QString &text) {
    return lookup(requestPhrase(text)).hasMatch();
}
Action resolveBinding(QString text, const Bindings &names, const Bindings &chords) {
    QString phrase = requestPhrase(text);
    const auto question = lookup(phrase);
    if (question.hasMatch())
        phrase = question.captured(1);
    static const QRegularExpression closeWindow(
        "^close (?:(?:the|this|that|my) )?(?:(?:current|active) )?(?:window|app|application)$");
    if (closeWindow.match(phrase).hasMatch() || phrase == "close") {
        if (!question.hasMatch())
            return {"close", {}, {}, {}, true};
        phrase = "close window";
    }
    static const QRegularExpression prefix(
        R"(^(?:open up|open|launch|start|bring up|take me to|show me|show|use|run|trigger|press|hit) (?:the |my )?(?:shortcut (?:for )?)?)");
    const bool explicitRequest = phrase.contains(prefix);
    if (explicitRequest) {
        phrase.remove(prefix);
        phrase.remove(QRegularExpression(" shortcut$"));
    }
    static const QRegularExpression direct(
        R"(^(?:switch |go |move |jump |swap |focus |next |previous |former |toggle |float |minimize|expand |shrink |restore |cycle |workspace |work space |desktop |bar panel |full ?screen|tiled full screen|turn the brightness |brightness |keyboard brightness |volume |take a screen ?shot|screenshot|select all|copy|cut|paste|universal |play|pause|dismiss |show |mute |unmute |set reminder|lock system))");
    if (!explicitRequest && !question.hasMatch() && !direct.match(phrase).hasMatch())
        return {};
    QString chord;
    if (explicitRequest) {
        const auto requested = spokenChord(phrase);
        if (chords.contains(requested) &&
            (requested.contains('+') || text.startsWith("press ", Qt::CaseInsensitive)))
            chord = requested;
    }
    QString name = chord.isEmpty() ? matchName(phrase, names) : chords.value(chord);
    if (name.isEmpty() && explicitRequest) {
        auto simpler = phrase;
        simpler.remove(QRegularExpression("^(?:a |an )?(?:new )?(?:app )?"));
        simpler.remove(QRegularExpression(" (?:web )?app$"));
        if (simpler != phrase)
            name = matchName(simpler, names);
    }
    if (name.isEmpty() && explicitRequest && !question.hasMatch())
        name = exactName(requestPhrase(text), names);
    if (name.isEmpty() && (question.hasMatch() || requestPhrase(text).startsWith("run shortcut ")))
        return {"missing", {}, {}, {}, false};
    if (name.isEmpty() && explicitRequest && !question.hasMatch() &&
        (phrase.startsWith("super ") || phrase.startsWith("super+")))
        return {"missing", {}, {}, {}, false};
    if (name.isEmpty())
        return {};
    if (chord.isEmpty())
        chord = names.value(name);
    if (question.hasMatch())
        return {"lookup", chord, name, {}, false};
    if (name == "Close window" || chord == names.value("Close window"))
        return {"close", {}, {}, {}, true};
    if (chords.contains(chord) && names.value(name) != chord)
        return {"shortcut", chord, name, {}, false};
    return {"open", name, {}, {}, false};
}
Action localAction(QString text, const Bindings &apps) {
    return resolveBinding(text, apps, {});
}

// A large desktop can contain hundreds of shortcuts. Expose only named
// launchers relevant to this task. Raw commands and system keys stay local.
Bindings namedLaunchers(QString goal, const DesktopBindings &desktop, const Bindings &names) {
    Bindings result;
    static const QRegularExpression nextStep(R"(\s+(?:and(?: then)?|then)\s+)",
                                             QRegularExpression::CaseInsensitiveOption);
    const auto first = localAction(goal.section(nextStep, 0, 0), names);
    if (first.name == "open" && desktop.launchers.contains(first.chord(names)))
        result.insert(first.value, first.chord(names));
    const auto words =
        " " + goal.toCaseFolded().replace(QRegularExpression(R"([^\p{L}\p{N}+#]+)"), " ").simplified() + " ";
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        if (desktop.launchers.contains(it.value()) && words.contains(" " + it.key().toCaseFolded() + " "))
            result.insert(it.key(), it.value());
    }
    return result;
}
