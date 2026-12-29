#include "backend.h"
#include <QRegularExpression>
#include <QJsonDocument>
#include <QTextStream>

namespace {
QString label(QString chord) {
    auto keys = chord.split('+');
    if (keys.last().size() == 1)
        keys.last() = keys.last().toUpper();
    if (keys.last() == "Escape")
        keys.last() = "Esc";
    return keys.join(" + ");
}
} // namespace

void Backend::refreshShortcuts() {
    if (qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT"))
        return;
    if (shortcutReader.state() == QProcess::NotRunning)
        shortcutReader.start("hyprctl", {"-j", "binds"});
}

void Backend::readBindings(const QJsonArray &list) {
    keys = discoverBindings(list);
    interfaceKey = keys.interfaceKey.isEmpty() ? "Super + Shift + G" : label(keys.interfaceKey);
    liveKey = keys.liveKey.isEmpty() ? "Super + Shift + Z" : label(keys.liveKey);
    stopKey = keys.stopKey.isEmpty() ? "Super + Alt + Esc" : label(keys.stopKey);
    applyShortcuts();
}

QStringList Backend::shortcuts() const {
    QStringList list;
    for (auto it = apps.cbegin(); it != apps.cend(); ++it)
        list << it.key() + "\t" + it.value();
    for (auto it = keys.chords.cbegin(); it != keys.chords.cend(); ++it)
        if (apps.value(it.value()) != it.key())
            list << it.value() + "\t" + it.key();
    list.sort(Qt::CaseInsensitive);
    return list;
}

QStringList Backend::launchers() const {
    QStringList list;
    for (auto it = keys.chords.cbegin(); it != keys.chords.cend(); ++it)
        if (it.key() != keys.names.value("Close window"))
            list << it.value() + "  ·  " + label(it.key());
    list.sort(Qt::CaseInsensitive);
    return list;
}
QStringList Backend::personal() const {
    QStringList list;
    for (auto it = aliases.cbegin(); it != aliases.cend(); ++it) {
        auto info = it.value().toStringList();
        bool active = keys.chords.contains(info.value(0)) && keys.chords.value(info.value(0)) == info.value(1);
        list << it.key() + "\t" + (active ? label(info.value(0)) : tr("Unavailable"));
    }
    return list;
}
bool Backend::addShortcut(QString name, QString choice) {
    name = name.simplified();
    static const QRegularExpression safeName("^[\\p{L}\\p{N}][\\p{L}\\p{N} .&'_-]{0,39}$");
    if (phase != "idle" || !safeName.match(name).hasMatch() ||
        keys.names.keys().contains(name, Qt::CaseInsensitive) ||
        aliases.keys().contains(name, Qt::CaseInsensitive) ||
        name.compare("Close window", Qt::CaseInsensitive) == 0)
        return false;
    for (const auto &existing : apps.keys())
        if (spokenKey(existing) == spokenKey(name))
            return false;
    for (auto it = keys.chords.cbegin(); it != keys.chords.cend(); ++it) {
        if (it.key() == keys.names.value("Close window"))
            continue;
        if (it.value() + "  ·  " + label(it.key()) != choice)
            continue;
        aliases[name] = QStringList{it.key(), it.value()};
        settings.setValue("launchers", aliases);
        applyShortcuts();
        return true;
    }
    return false;
}

void Backend::removeShortcut(QString name) {
    if (phase != "idle" || !aliases.remove(name))
        return;
    settings.setValue("launchers", aliases);
    applyShortcuts();
}

void Backend::applyShortcuts() {
    apps = keys.names;
    for (auto it = aliases.cbegin(); it != aliases.cend(); ++it) {
        auto info = it.value().toStringList();
        if (info.size() == 2 && keys.chords.contains(info[0]) && keys.chords.value(info[0]) == info[1] &&
            !keys.names.keys().contains(it.key(), Qt::CaseInsensitive))
            apps[it.key()] = info[0];
    }
    emit bindingsChanged();
    emit changed();
}

Action Backend::resolve(const QString &command) const {
    auto match = resolveBinding(command, apps, keys.chords);
    if (match.name == "missing" && bindingQuestion(command)) {
        // Manual entries can answer a lookup. Never send their chords.
        Bindings reference;
        for (const auto &row : keys.manual)
            reference[row.section('\t', 0, 0)] = row.section('\t', 1, 1);
        auto manual = resolveBinding(command, reference, {});
        if (manual.name == "lookup")
            return manual;
    }
    return match;
}

bool Backend::tryBinding() {
    auto found = resolve(goal);
    if (found.name.isEmpty() && control() && !nonCommand(goal) && !spoken.command.isEmpty() &&
        spoken.command != requestPhrase(goal))
        found = resolve(spoken.command);
    if (found.name == "lookup") {
        finish(found.message, label(found.value));
        return true;
    }
    if (found.name == "missing") {
        finish(tr("No matching shortcut. Check F1 in the command bar."));
        return true;
    }
    if ((live ? !control() : prefs["mode"].toInt() == 0) || found.name.isEmpty() || found.chord(apps).isEmpty())
        return false;
    action = found;
    local = true;
    foreground(
        [this] {
            const auto name = keys.chords.value(action.chord(apps)).toLower();
            if (terminalWindow(app) && (name.startsWith("universal ") || name == "paste" || name == "select all")) {
                finish(tr("Glide can scroll here, but can’t enter terminal commands."));
                return;
            }
            if (action.name == "close")
                propose();
            else
                execute();
        },
        frame.isNull());
    return true;
}

void Backend::sendBinding() {
    // An approval, a screen check or model latency may span a config reload.
    // Recheck both the actual binding and its description before sending.
    const auto chord = action.chord(apps);
    const auto name = keys.chords.value(chord);
    run("hyprctl", {"-j", "binds"}, [this, chord, name](QByteArray data) {
        auto now = discoverBindings(QJsonDocument::fromJson(data).array());
        if (chord.isEmpty() || name.isEmpty() || now.chords.value(chord) != name ||
            (action.name == "close" && now.names.value("Close window") != chord) ||
            (!local && action.name == "open" && !now.launchers.contains(chord))) {
            finish(tr("Shortcut changed. Check F1 and try again."));
            return;
        }
        foreground([this, chord] {
            if (sendKey(chord))
                next();
            else
                finish(tr("Wayland keyboard unavailable."));
        });
    });
}

int inspectShortcuts(bool resolveOnly, const QString &phrase) {
    QProcess read;
    read.start("hyprctl", {"-j", "binds"});
    if (!read.waitForFinished(3000) || read.exitCode() != 0) {
        QTextStream(stderr) << "Unable to read Hyprland shortcuts.\n";
        return 1;
    }
    const auto doc = QJsonDocument::fromJson(read.readAllStandardOutput());
    if (!doc.isArray()) {
        QTextStream(stderr) << "Run Glide inside your Hyprland session.\n";
        return 1;
    }
    Backend backend;
    backend.readBindings(doc.array());
    QTextStream out(stdout);
    if (resolveOnly) {
        auto action = backend.resolve(phrase);
        auto chord = action.name == "lookup" ? action.value : backend.chordFor(action);
        if (chord.isEmpty()) {
            out << "No matching desktop shortcut\n";
            return 2;
        }
        out << (action.name == "open"    ? action.value
                : action.name == "close" ? "Close window"
                                         : action.message)
            << '\t' << chord << '\n';
    } else {
        for (auto row : backend.shortcuts())
            out << row << '\n';
        for (auto row : backend.manualKeys())
            out << row << "\tmanual\n";
    }
    return 0;
}
