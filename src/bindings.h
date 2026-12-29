#pragma once
#include "actions.h"
#include <QSet>

// Index only descriptions and keyboard chords. A Hyprland dispatcher argument
// can contain private data or shell code and is never a source of commands.
struct DesktopBindings {
    Bindings names;  // preferred chord for a spoken name
    Bindings chords; // every usable chord, including alternatives
    QStringList manual;
    QSet<QString> launchers;
    QString interfaceKey, liveKey, stopKey;
};
DesktopBindings discoverBindings(const QJsonArray &list);
int inspectShortcuts(bool resolveOnly, const QString &phrase);
QString keyboardSymbol(QString key, int keycode = 0);
QString spokenKey(QString name);
bool bindingQuestion(const QString &text);
Action resolveBinding(QString text, const Bindings &names, const Bindings &chords);
Bindings namedLaunchers(QString goal, const DesktopBindings &desktop, const Bindings &names);
