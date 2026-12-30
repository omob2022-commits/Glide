#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

#include "backend.h"
#include "focus.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

} // namespace

class GlideTests : public QObject {
    Q_OBJECT

    QTemporaryDir prefs;
private slots:
    void initTestCase() { qputenv("XDG_CONFIG_HOME",prefs.path().toUtf8()); QQuickStyle::setStyle("Material"); }

    void freshPreferences() {
        Backend b;
        QCOMPARE(b.prefs["scope"].toInt(), 1);
        QCOMPARE(b.prefs["liveMode"].toInt(), 2);
        QCOMPARE(b.prefs["liveEngine"].toInt(), 0);
        QCOMPARE(b.prefs["mode"].toInt(), 2);
        QCOMPARE(b.prefs["reserve"].toInt(), 5);
        QVERIFY(b.prefs["autoVoice"].toBool() && b.prefs["top"].toBool());
    }

    void clearIsLocalAndScoped() {
        for (auto phrase : {"Clear text on screen.", "Glide, clear the text on the screen!", "clear text",
                            "Hide the chat bubbles", "Please remove the text from my screen.",
                            "clear on-screen text", "Clear the screen please"})
            QVERIFY2(Backend::isClearRequest(phrase), phrase);
        for (auto phrase : {"type clear text on screen", "How do I clear text on screen?", "clear this document",
                            "remove the text in the editor", "delete my chat"})
            QVERIFY2(!Backend::isClearRequest(phrase), phrase);
        Backend b;
        b.live = b.muted = true;
        b.reply = "Keep this in memory";
        b.phase = "watching";
        b.clearText();
        QVERIFY(b.cleared && b.live && b.muted);
        QCOMPARE(b.phase, QString("watching"));
        b.liveText("Clear text on screen.");
        QVERIFY(b.cleared && b.live && b.muted);
        QCOMPARE(b.phase, QString("idle"));
        QVERIFY(b.transcript.isEmpty());
        b.stop();
        QVERIFY(!b.cleared);
    }

    void optInShortcuts() {
        QJsonObject entry{{"description", "Personal notebook"},
                          {"dispatcher", "HL.Dispatcher(exec_cmd)"},
                          {"modmask", 69},
                          {"key", "J"}};
        QJsonObject glide{
            {"description", "Glide: show or interrupt"}, {"dispatcher", "exec"}, {"modmask", 65}, {"key", "Y"}};
        Backend b;
        b.readBindings({entry, glide});
        QCOMPARE(b.interfaceKey, QString("Super + Shift + Y"));
        QCOMPARE(b.launchers().size(), 1);
        QCOMPARE(b.chordFor(b.resolve("open personal notebook")), "Super+Ctrl+Shift+j");
        QVERIFY(!b.addShortcut("Notes", "Super+q"));
        QVERIFY(b.addShortcut("Notes", b.launchers().first()));
        QVERIFY(!b.addShortcut("notes", b.launchers().first()));
        QVERIFY(b.shortcuts().contains("Notes\tSuper+Ctrl+Shift+j"));
        Backend reopened;
        reopened.readBindings({entry});
        QCOMPARE(reopened.shortcuts(), b.shortcuts());
        reopened.readBindings({entry, entry});
        QVERIFY(reopened.shortcuts().isEmpty());
        entry["description"] = "Different action";
        reopened.readBindings({entry});
        QCOMPARE(reopened.shortcuts(), QStringList{"Different action\tSuper+Ctrl+Shift+j"});
        QVERIFY(reopened.resolve("open Notes").name.isEmpty());
        reopened.removeShortcut("Notes");
        QVERIFY(reopened.personal().isEmpty());
    }

    void streamContainsOnlyMessage() {
        QCOMPARE(Planner::messagePrefix("{\"action\":\"done\",\"message\":\"Hel"), QString("Hel"));
        QCOMPARE(Planner::messagePrefix("{\"value\":\"hello\",\"message\" : \"Use \\\"OK\\\"\",\"review\":false}"),
                 QString("Use \"OK\""));
        QVERIFY(Planner::messagePrefix("{\"value\":\"message\",\"review\":false}").isEmpty());
        QVERIFY(Planner::messagePrefix("{\"message\":\"bad\\u12").isEmpty());
        QVERIFY(Planner::messagePrefix("{\"other\":{\"message\":\"secret\"}}").isEmpty());
    }

    void liveSessionDoesNotTakeFocus() {
        Backend b;
        b.live = b.muted = true;
        for (QString phase :
             {"hearing", "starting", "seeing", "thinking", "acting", "settling", "watching", "idle"}) {
            b.phase = phase;
            QVERIFY(!b.editing());
        }
        b.reply = "Try this";
        b.controls();
        QVERIFY(b.panel && b.editing());
        QCOMPARE(b.reply, QString("Try this"));
        b.setOption("liveMode", 0);
        b.setOption("liveEngine", 2);
        b.setOption("liveEngine", 5);
        QCOMPARE(b.prefs["liveEngine"].toInt(), 2);
        b.setOption("liveEngine", 0);
        b.controls();
        QVERIFY(!b.editing());
        b.liveText("Glide, pause sharing.");
        QVERIFY(b.paused);
        b.liveText("resume sharing");
        QVERIFY(!b.paused);
        b.liveText("stop listening");
        QVERIFY(!b.live && b.reply.isEmpty() && b.transcript.isEmpty());
    }

    void liveInterruptDropsPendingWork() {
        Backend b;
        b.live = b.muted = true;
        b.phase = "thinking";
        b.transcript = "where is it";
        b.reply = "Look";
        b.liveText("Cancel.");
        QCOMPARE(b.phase, QString("idle"));
        QVERIFY(b.live && b.reply.isEmpty() && b.transcript.isEmpty());
        b.liveText("end session");
        QVERIFY(!b.live);
    }

    void liveHistoryIsLocalAndScoped() {
        Backend b;
        b.setOption("liveMode", 2);
        b.live = b.muted = true;
        // Invalid schedules produce a local response with no model or input.
        for (int n = 101; n <= 115; ++n)
            b.liveText(QString("scroll down %1 times").arg(n));
        QCOMPARE(b.recent.size(), 12);
        const auto reply = b.reply;
        QVERIFY(!reply.isEmpty());
        b.liveText("Clear text on screen");
        QVERIFY(b.cleared && b.reply.isEmpty());
        b.liveText("Could you show me your last reply again?");
        QCOMPARE(b.reply, reply);
        QCOMPARE(b.transcript, QString("scroll down 115 times"));
        QCOMPARE(b.recent.size(), 12);
        QVERIFY(!b.cleared);
        b.pauseSharing();
        QVERIFY(b.recent.isEmpty() && b.reply.isEmpty());
        b.liveText("show last reply");
        QCOMPARE(b.reply, QString("No recent replies."));
        b.pauseSharing();
        b.liveText("scroll up every second");
        QCOMPARE(b.recent.size(), 1);
        b.setOption("scope", 0);
        QVERIFY(b.recent.isEmpty() && b.reply.isEmpty());
        b.setOption("scope", 1);
        b.liveText("scroll up every second");
        b.endLive();
        QVERIFY(b.recent.isEmpty());
    }

    void livePreferencesPersist() {
        Backend b;
        b.live = b.muted = true;
        b.setOption("liveEngine", 3);
        b.setOption("speechPause", 2);
        b.setOption("hideAfter", 2);
        b.setOption("liveEngine", 4);
        b.setOption("speechPause", 3);
        b.setOption("hideAfter", -1);
        Backend reopened;
        QCOMPARE(reopened.prefs["liveEngine"].toInt(), 3);
        QCOMPARE(reopened.prefs["speechPause"].toInt(), 2);
        QCOMPARE(reopened.prefs["hideAfter"].toInt(), 2);
        b.setOption("liveEngine", 0);
        b.setOption("speechPause", 1);
        b.setOption("hideAfter", 0);
    }

    void submissionKeepsKeyboardFocus() {
        Backend backend;
        backend.submit("What is on this screen?");
        QCOMPARE(backend.phase, QString("starting"));
        QVERIFY(backend.editing());
        for (const char *phase : {"budget", "seeing", "share", "thinking", "review", "waiting", "settling"}) {
            backend.phase = phase;
            QVERIFY2(backend.editing(), phase);
        }
        backend.phase = "acting";
        QVERIFY(!backend.editing());
        backend.stop();
        QVERIFY(backend.editing());
    }
    void desktopAndWindowFocus() {
        QJsonObject screen{{"name","eDP-1"},{"width",1920},{"height",1080},{"scale",1.25},
                           {"activeWorkspace",QJsonObject{{"name","5"}}},{"focused",true}};
        auto blank = Focus::resolve({}, {screen});
        QCOMPARE(blank.kind, Focus::Desktop);
        QCOMPARE(blank.bounds, QRect(0,0,1536,864));
        QJsonObject app{{"class","example"},{"address","0x123"},{"pid",42},{"workspace",QJsonObject{{"name","5"}}},
                        {"at",QJsonArray{88,10}},{"size",QJsonArray{360,440}}};
        auto focused=Focus::resolve(app,{screen});
        QCOMPARE(focused.kind, Focus::Window);
        QCOMPARE(focused.bounds,QRect(88,10,360,440));
        app["workspace"]=QJsonObject{{"name","special:qconsole"}};
        QCOMPARE(Focus::resolve(app,{screen}).kind, Focus::Desktop);
        screen["specialWorkspace"]=app["workspace"];
        QCOMPARE(Focus::resolve(app,{screen}).kind, Focus::Window);
        QVERIFY(Focus::resolve({},{screen}).id!=blank.id);
        screen["solitaryBlockedBy"]=QJsonArray{"LOCK"};
        QCOMPARE(Focus::resolve({}, {screen}).kind, Focus::Locked);
        QCOMPARE(Focus::resolve(app, {screen}).kind, Focus::Locked);
        QCOMPARE(Focus::resolve({}, {}).kind, Focus::Unavailable);
    }
    void personalBindings() {
        auto map = discoverBindings({QJsonObject{{"description", "Close window"},
                                                 {"modmask", 64},
                                                 {"key", "W"},
                                                 {"dispatcher", "HL.Dispatcher(close)"}},
                                     QJsonObject{{"description", "Close window"}, {"modmask", 64}, {"key", "Q"}},
                                     QJsonObject{{"description", "Google Maps"}, {"modmask", 68}, {"key", "Q"}},
                                     QJsonObject{{"description", "Passwords"}, {"modmask", 65}, {"key", "SLASH"}},
                                     QJsonObject{{"description", "Calculator"}, {"modmask", 65}, {"key", "Q"}},
                                     QJsonObject{{"description", "Steam"}, {"modmask", 65}, {"key", "S"}}})
                       .names;
        QCOMPARE(localAction("Open Steam.", map).chord(map), QString("Super+Shift+s"));
        QCOMPARE(localAction("open maps", map).chord(map), QString("Super+Ctrl+q"));
        QCOMPARE(localAction("close this window", map).chord(map), QString("Super+w"));
        QVERIFY(localAction("close this window", map).confirm(2));
        QVERIFY(localAction("open Passwords", map).name.isEmpty());
        QVERIFY(localAction("open Steam and search", map).name.isEmpty());
    }
    void discoverFromActiveSession() {
        QJsonObject custom{{"description", "Field Notes (Sparrow)"},
                           {"modmask", 12},
                           {"key", "F11"},
                           {"dispatcher", "exec"},
                           {"arg", "private argument"}};
        Backend b;
        b.readBindings(
            {custom,
             QJsonObject{{"description", "Switch to workspace 3"},
                         {"keycode", 12},
                         {"modmask", 64},
                         {"dispatcher", "function: x"}},
             QJsonObject{{"description", "Focus on left window"},
                         {"key", "LEFT"},
                         {"modmask", 64},
                         {"dispatcher", "HL.Dispatcher(focus)"}},
             QJsonObject{{"description", "Apps"},
                         {"key", "SPACE"},
                         {"modmask", 72},
                         {"dispatcher", "HL.Dispatcher(global)"}},
             QJsonObject{{"description", "Toggle console"}, {"keycode", 49}, {"modmask", 64}},
             QJsonObject{{"description", "Brightness up"}, {"key", "XF86MonBrightnessUp"}, {"modmask", 0}},
             QJsonObject{{"description", "Glide: stop and hide"}, {"key", "Escape"}, {"modmask", 65}}});
        QCOMPARE(b.chordFor(b.resolve("please open Sparrow")), "Ctrl+Alt+F11");
        QCOMPARE(b.chordFor(b.resolve("open field notes")), "Ctrl+Alt+F11");
        QCOMPARE(b.chordFor(b.resolve("open the Sparrow app")), "Ctrl+Alt+F11");
        QCOMPARE(b.chordFor(b.resolve("workspace three")), "Super+3");
        QCOMPARE(b.chordFor(b.resolve("go to workspace number three")), "Super+3");
        QCOMPARE(b.chordFor(b.resolve("press super plus three")), "Super+3");
        QCOMPARE(b.chordFor(b.resolve("focus left")), "Super+Left");
        QCOMPARE(b.chordFor(b.resolve("open Apps")), "Super+Alt+space");
        QCOMPARE(b.chordFor(b.resolve("toggle console")), "Super+grave");
        QCOMPARE(b.chordFor(b.resolve("brightness up")), "XF86MonBrightnessUp");
        QCOMPARE(b.chordFor(b.resolve("press alt control f11")), "Ctrl+Alt+F11");
        QCOMPARE(b.resolve("what's my shortcut for Sparrow?").name, "lookup");
        QCOMPARE(b.resolve("What’s the hotkey for opening Sparrow?").name, "lookup");
        QCOMPARE(b.resolve("What’s the hotkey for an unbound app?").name, "missing");
        QCOMPARE(b.stopKey, "Super + Shift + Esc");
        QVERIFY(!b.shortcuts().join(" ").contains("private argument"));
        for (auto text : {"don't open Sparrow", "type open Sparrow", "should I open Sparrow?",
                          "open Sparrow and send this", "open Glide: stop and hide"})
            QVERIFY2(b.resolve(text).name.isEmpty(), text);
        custom["key"] = "comma";
        b.readBindings({custom});
        QCOMPARE(b.chordFor(b.resolve("Open Sparrow.")), "Ctrl+Alt+comma");
        QVERIFY(b.resolve("toggle console").name.isEmpty());
        b.readBindings({});
        QVERIFY(b.shortcuts().isEmpty());
    }
    void aliasesAndConflicts() {
        Backend b;
        QJsonObject first{{"description", "Oak (Editor)"}, {"modmask", 65}, {"key", "Y"}, {"dispatcher", "exec"}};
        auto second = first;
        second["description"] = "Oak (Journal)";
        b.readBindings({first, second});
        QVERIFY(b.shortcuts().isEmpty());
        second["key"] = "K";
        b.readBindings({first, second});
        QVERIFY(b.resolve("open Oak").name.isEmpty());
        QCOMPARE(b.chordFor(b.resolve("open journal")), "Super+Shift+k");
        second["description"] = first["description"];
        b.readBindings({first, second});
        QCOMPARE(b.shortcuts().size(), 2);
        QCOMPARE(b.chordFor(b.resolve("press super shift y")), "Super+Shift+y");
        QCOMPARE(b.chordFor(b.resolve("press super shift k")), "Super+Shift+k");
        const auto catalog = discoverBindings({first, second});
        QVERIFY(namedLaunchers("help me read this", catalog, catalog.names).isEmpty());
        QVERIFY(namedLaunchers("Open editor and scroll", catalog, catalog.names).contains("Oak (Editor)"));
        QVERIFY(
            !Action::parse({{"action", "shortcut"}, {"value", "Super+Shift+k"}}).valid({}, catalog.names, false));
        for (auto flag : {"release", "longPress", "mouse", "non_consuming"}) {
            auto modified = second;
            modified[flag] = true;
            b.readBindings({modified});
            QVERIFY(b.shortcuts().isEmpty());
            QCOMPARE(b.manualKeys().size(), 1);
        }
        second["submap"] = "resize";
        b.readBindings({second});
        QVERIFY(b.shortcuts().isEmpty());
        QCOMPARE(b.resolve("What's my shortcut for oak editor?").name, "lookup");
    }
    void liveCommands() {
        for (auto text : {"Scroll", "scroll for me", "Could you scroll down for me?", "Swipe down.",
                          "Hey Glide, please scroll the page down!"}) {
            auto a = liveNavigation(text);
            QCOMPARE(a.name, "scroll");
            QCOMPARE(a.value, "3");
            QVERIFY(a.navigation());
        }
        QCOMPARE(liveNavigation("Scroll up a little.").value, "-1");
        QCOMPARE(liveNavigation("now swipe down twice").repetitions, 2);
        QCOMPARE(liveNavigation("go to the next video").value, "Down");
        QCOMPARE(liveNavigation("previous video").value, "Up");
        QCOMPARE(liveNavigation("Switch to the next tab").value, "Ctrl+Tab");
        QCOMPARE(liveNavigation("Open a new tab").value, "Ctrl+t");
        QCOMPARE(liveNavigation("Restore the last tab").value, "Ctrl+Shift+t");
        for (auto text : {"Close this tab.", "close my browser tab", "Please close the current tab for me!"}) {
            auto a = liveNavigation(text);
            QCOMPARE(a.value, "Ctrl+w");
            QVERIFY(!a.navigation());
            QCOMPARE(a.repetitions, 1);
        }
        QCOMPARE(liveNavigation("close two tabs").repetitions, 2);
        QCOMPARE(liveNavigation("close 3 tabs").repetitions, 3);
        QCOMPARE(liveNavigation("close all tabs in this window").value, "Ctrl+Shift+w");
        QVERIFY(!allowedKeys().contains("Ctrl+Shift+w"));
        QCOMPARE(Action::parse({{"action", "key"}, {"value", "Ctrl+w"}, {"repetitions", 10}}).repetitions, 1);
        Bindings apps{{"TikTok", "Super+Shift+t"}, {"Close window", "Super+w"}};
        QCOMPARE(localAction("Can you please open Tik Tok for me?", apps).chord(apps), "Super+Shift+t");
        QCOMPARE(localAction("close the active window please", apps).chord(apps), "Super+w");
        for (auto text : {"don't close this tab", "How do I close this tab?", "type scroll down", "close my tabs",
                          "close this tab and quit", "do not scroll", "scroll until you see it", "close this cab",
                          "Close the second tab", "close all windows", "scroll down and click", "close 11 tabs"}) {
            QVERIFY2(liveNavigation(text).name.isEmpty(), text);
            QVERIFY2(localAction(text, apps).name.isEmpty(), text);
        }
    }
    void conversationalRequests() {
        for (auto text :
             {"Would you mind closing the tab for me?", "Ditch this tab.",
              "Hey Glide, could you just get rid of the current tab please?", "Close out of the tab I'm on."})
            QCOMPARE(SpokenRequest::parse(text).direct().value, "Ctrl+w");
        for (auto text : {"Shut this window down", "Would you mind closing the app?",
                          "I need you to exit out of this application."})
            QCOMPARE(SpokenRequest::parse(text).direct().name, "close");
        QCOMPARE(SpokenRequest::parse("A little farther down the page would be great").needsIntent(), true);
        QCOMPARE(SpokenRequest::parse("Nudge this page up a little").direct().value, "-1");
        QCOMPARE(SpokenRequest::parse("Take me a bit further down the page.").direct().value, "1");
        QCOMPARE(SpokenRequest::parse("Could you move down the feed?").direct().value, "3");
        for (auto text : {"Don't close this window", "How do I close this tab?", "Type close the tab five times",
                          "I said do not scroll", "Read this: close this window", "Tell me how to scroll",
                          "Never ditch this tab", "What if I scroll five times?"}) {
            const auto request = SpokenRequest::parse(text);
            QVERIFY2(!request.scheduled && !request.needsIntent() && request.direct().name.isEmpty(), text);
        }
        QVERIFY(intentAction("Super+w").name.isEmpty());
        QVERIFY(intentAction("type anything").name.isEmpty());
        QVERIFY(!canRepeat(intentAction("close_window")));
        QVERIFY(!canRepeat(intentAction("close_tab")));
        QVERIFY(canRepeat(intentAction("next_video")));
        for (const auto &name : intentNames())
            QVERIFY2(name == "screen" || name == "clarify" || !intentAction(name).name.isEmpty(), qPrintable(name));
    }
    void contextualRequests() {
        const auto more = SpokenRequest::parse("another three");
        QVERIFY(more.again && !more.invalid);
        QCOMPARE(more.count, 3);
        QVERIFY(more.followUp(liveShortcut("click here")).name.isEmpty());
        const auto scroll = SpokenRequest::parse("Go back to scrolling twice");
        QCOMPARE(scroll.topic, "scroll");
        QCOMPARE(scroll.count, 2);
        QCOMPARE(SpokenRequest::parse("keep switching tabs").topic, "tabs");
        QCOMPARE(SpokenRequest::parse("reverse the zoom").followUp(intentAction("zoom_in")).value, "Ctrl+minus");
        QCOMPARE(SpokenRequest::parse("move a lot further").followUp(intentAction("scroll_up")).value, "-6");
        QVERIFY(answerFollowUp("Could you make that shorter?"));
        QVERIFY(answerFollowUp("Translate your reply into Hebrew"));
        QVERIFY(!answerFollowUp("type make that shorter"));
        QVERIFY(!SpokenRequest::parse("Do not keep scrolling").again);
    }
    void directionalCorrections() {
        QVERIFY(SpokenRequest::parse("We overshot it, back up a touch").mayAdjust());
        QVERIFY(!SpokenRequest::parse("Click the other direction button").mayAdjust());
        QVERIFY(!SpokenRequest::parse("Type a bit more").mayAdjust());
        QCOMPARE(navigationLabel(intentAction("scroll_down")), "scroll_down");
        QCOMPARE(navigationLabel(intentAction("zoom_in")), "zoom_in");
        QVERIFY(navigationLabel(intentAction("new_tab")).isEmpty());
        QVERIFY(navigationLabel(liveShortcut("click here")).isEmpty());
        auto reverse = SpokenRequest::parse("No, go the other way twice please.");
        QVERIFY(reverse.again);
        QCOMPARE(reverse.count, 2);
        QCOMPARE(reverse.followUp(intentAction("scroll_down")).value, "-3");
        QCOMPARE(reverse.followUp(intentAction("next_video")).value, "Up");
        QCOMPARE(reverse.followUp(intentAction("previous_tab")).value, "Ctrl+Tab");
        QCOMPARE(reverse.followUp(intentAction("zoom_in")).value, "Ctrl+minus");
        QCOMPARE(reverse.followUp(liveShortcut("volume up")).value, "5%-");
        const auto small = SpokenRequest::parse("Just a little more");
        QVERIFY(small.again);
        QCOMPARE(small.followUp(intentAction("scroll_up")).value, "-1");
        QCOMPARE(SpokenRequest::parse("No, I meant down").followUp(intentAction("scroll_up")).value, "3");
        QVERIFY(!SpokenRequest::parse("Go down a bit").again);
        for (const auto &a : {liveShortcut("click here"), intentAction("close_tab"), intentAction("new_tab"),
                              liveShortcut("paste"), liveShortcut("undo")}) {
            QVERIFY(reverse.followUp(a).name.isEmpty());
            QVERIFY(small.followUp(a).name.isEmpty());
        }
        for (auto text : {"Type a little more", "Don't go the other way", "Can I go the other way?"})
            QVERIFY(!SpokenRequest::parse(text).again);
    }
    void requestedRepetitions() {
        for (auto text : {"Scroll down once every second for five seconds.",
                          "scroll down every 1 second for 5 seconds", "Scroll down five times once a second.",
                          "scroll down 5 times, one second apart", "Every second for five seconds, scroll down.",
                          "Can you scroll down once per second for the next five seconds?"}) {
            const auto request = SpokenRequest::parse(text);
            QVERIFY2(request.scheduled && !request.invalid, text);
            QCOMPARE(request.count, 5);
            QCOMPARE(request.intervalMs, 1000);
            QCOMPARE(request.direct().value, "3");
        }
        auto half = SpokenRequest::parse("click here every 500 ms for three seconds");
        QCOMPARE(half.count, 6);
        QCOMPARE(half.intervalMs, 500);
        QCOMPARE(half.direct().name, "pointer");
        QCOMPARE(SpokenRequest::parse("swipe down 5x").count, 5);
        QCOMPARE(SpokenRequest::parse("press tab twenty-one times").count, 21);
        QCOMPARE(SpokenRequest::parse("scroll up five times").direct().value, "-3");
        QCOMPARE(SpokenRequest::parse("next video five times").direct().value, "Down");
        QCOMPARE(SpokenRequest::parse("click the bell five times").command, "click the bell");
        QCOMPARE(SpokenRequest::parse("Give me five clicks here").count, 5);
        QCOMPARE(SpokenRequest::parse("Give me five clicks here").direct().name, "pointer");
        QCOMPARE(SpokenRequest::parse("Hit the down arrow five times").direct().value, "Down");
        for (auto text : {"again", "do it 5 more times", "repeat that twice", "five more times",
                          "do that once every second for five seconds"})
            QVERIFY2(SpokenRequest::parse(text).again, text);
        for (auto text : {"scroll down zero times", "scroll down 9999 times", "scroll down every second",
                          "click here every 0 seconds for 5 seconds", "click here twice five times"})
            QVERIFY2(SpokenRequest::parse(text).invalid, text);
        for (auto text : {"type five times", "Google five times", "find on this page 5 times", "wait a second"})
            QVERIFY2(!SpokenRequest::parse(text).scheduled, text);
    }
    void directControl() {
        QCOMPARE(liveShortcut("click here").value, "click");
        QCOMPARE(liveShortcut("right-click where my mouse is").value, "right");
        QCOMPARE(liveShortcut("double click here").repetitions, 2);
        QVERIFY(liveShortcut("do not click here").name.isEmpty());
        QCOMPARE(liveShortcut("Hey Glide, could you zoom in for me?").value, "Ctrl+plus");
        QCOMPARE(liveShortcut("undo that").value, "Ctrl+z");
        QCOMPARE(liveShortcut("Paste it").value, "Ctrl+v");
        QCOMPARE(liveShortcut("turn it up").value, "5%+");
        QCOMPARE(liveShortcut("press enter").value, "Return");
        QCOMPARE(liveShortcut("type Close this tab!").value, "Close this tab!");
        QCOMPARE(liveShortcut("find on this page Glide.").value, "Glide");
        QCOMPARE(liveShortcut("search YouTube for rock & roll.").value,
                 "https://www.youtube.com/results?search_query=rock%20%26%20roll");
        QCOMPARE(liveShortcut("Google C++").value, "https://www.google.com/search?q=C%2B%2B");
        for (auto text : {"don't paste", "how do I undo that?", "read this: press enter", "paste and save",
                          "type hi\nReturn", "youtube", "search the screen for a button"})
            QVERIFY2(liveShortcut(text).name.isEmpty(), text);
        QVERIFY(liveShortcut("type " + QString(501, 'x')).name.isEmpty());
        for (auto name : {"search", "find", "volume"}) {
            Action proposed = Action::parse({{"action", name}, {"value", "whatever"}});
            QVERIFY(!proposed.valid({400,300}, {}, false));
        }
    }
    void combinedInput() {
        Action fill{"fill", "hello", {}, {45, 52}, false};
        QVERIFY(fill.valid({200,100}, {}, false));
        QVERIFY(!fill.valid({45,52}, {}, false));
        QVERIFY(!fill.valid({200,100}, {}, true));
        fill.value = "hello\n";
        QVERIFY(!fill.valid({200,100}, {}, false));
    }
    void browserTargets() {
        QVERIFY(requestsTabClose("Can you close the YouTube tab for me?"));
        QVERIFY(!requestsTabClose("don't close the tab"));
        QVERIFY(!requestsTabClose("what will close this tab"));
        QVERIFY(!requestsTabClose("close all except this tab"));
        QVERIFY(requestsWindowClose("Close Chrome", "google-chrome"));
        QVERIFY(requestsWindowClose("Quit the browser", "org.mozilla.firefox"));
        QVERIFY(!requestsWindowClose("close my browser", "kitty"));
        QVERIFY(!requestsWindowClose("close this tab", "google-chrome"));
        QVERIFY(!requestsWindowClose("never close this window", "google-chrome"));
        for (auto name : {"google-chrome", "chrome-www.tiktok.com__-Default", "org.chromium.Chromium",
                          "firefox", "Brave-browser", "zen-browser"})
            QVERIFY2(browserWindow(name), name);
        for (auto name : {"kitty", "org.omarchy.agent", "alacritty", "com.mitchellh.ghostty"}) {
            QVERIFY(terminalWindow(name));
            QVERIFY(!browserWindow(name));
        }
    }
    void actionPolicy(){
        Action a=Action::parse({{"action","click"},{"x",9},{"y",10},{"review",false}});
        QVERIFY(!a.valid({10,10},{},false));
        QVERIFY(a.valid({10,11},{},false));
        QVERIFY(!a.valid({10,11},{},true));
        QVERIFY(a.confirm(1));
        QVERIFY(!a.confirm(2));
        a.review=true;
        QVERIFY(a.confirm(2));
        a.name="type";a.value="secret\n";a.review=false;
        QVERIFY(!a.valid({}, {},false));
        a.value="normal text";
        QVERIFY(a.valid({}, {},false));
        QVERIFY(a.confirm(2));
        a.name="key";a.value="Super+w";
        QVERIFY(!a.valid({}, {},false));
        a.value="Return";
        QVERIFY(a.valid({}, {},false));
        QVERIFY(a.confirm(2));
        a.name="shell";QVERIFY(!a.valid({}, {},false));
    }
    void pacing(){
        QCOMPARE(Planner::interval(105,2200,90,0),9);
        QVERIFY(Planner::interval(120,2200,90,0)>Planner::interval(90,2200,90,0));
        QVERIFY(Planner::interval(105,2200,35,0)>Planner::interval(105,2200,90,0));
        QCOMPARE(Planner::interval(105,2200,0,8000),3);
    }
    void cancelBeforeShortcut(){
        Backend backend;
        backend.submit("open calculator");
        backend.stop();
        QTest::qWait(250);
        QCOMPARE(backend.phase,QString("idle"));
        QCOMPARE(backend.status,QString("Stopped"));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowLoadsAndAnswersTheKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Backend backend;

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));

        auto *field = item(window->contentItem(), "prompt");
        QVERIFY(field);
        QTest::keyClick(window, Qt::Key_A);
        QCOMPARE(field->property("text").toString(),QString("a"));
        qputenv("OMARCHY_LOOK_SCREENSHOT", "test");
        backend.readBindings({QJsonObject{{"description", "Mail app"}, {"modmask", 64}, {"key", "M"}},
                              QJsonObject{{"description", "Read news"}, {"modmask", 68}, {"key", "N"}}});
        QTest::keyClick(window, Qt::Key_F1);
        QTRY_COMPARE(window->property("page").toInt(), 2);
        qunsetenv("OMARCHY_LOOK_SCREENSHOT");
        auto *list = item(window->contentItem(), "bindingsList");
        auto *search = item(window->contentItem(), "shortcutSearch");
        QVERIFY(list && search);
        QTRY_COMPARE(list->property("count").toInt(), 2);
        QTest::keyClick(window, Qt::Key_M);
        QTRY_COMPARE(search->property("text").toString(), QString("m"));
        QTRY_COMPARE(list->property("count").toInt(), 1);
        search->setProperty("text", "Super + Ctrl + N");
        QTRY_COMPARE(list->property("count").toInt(), 1);
        search->setProperty("text", "no such action");
        QTRY_COMPARE(list->property("count").toInt(), 0);
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_COMPARE(window->property("page").toInt(),0);
        QTest::keyClick(window,Qt::Key_Comma,Qt::ControlModifier);
        QTRY_COMPARE(window->property("page").toInt(),1);
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_COMPARE(window->property("page").toInt(),0);
        backend.phase="review";backend.status="A test";backend.detail="Review";
        emit backend.changed();
        QTest::keyClick(window,Qt::Key_Escape);
        QTRY_COMPARE(backend.phase,QString("idle"));
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!window->isVisible());
        backend.setOption("liveMode", 2);
        backend.live = backend.muted = true;
        backend.liveText("scroll down 104 times");
        backend.liveText("scroll up 123 times");
        backend.panel = true;
        emit backend.changed();
        window->show();
        window->requestActivate();
        QTRY_VERIFY(window->isActive());
        auto *input = item(window->contentItem(), "liveInput");
        QVERIFY(input);
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_A);
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(input->property("text").toString(), QString("scroll up 123 times"));
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(input->property("text").toString(), QString("scroll down 104 times"));
        QTest::keyClick(window, Qt::Key_Down);
        QTest::keyClick(window, Qt::Key_Down);
        QCOMPARE(input->property("text").toString(), QString("a"));
        QTest::keyClick(window, Qt::Key_H, Qt::ControlModifier);
        QTRY_VERIFY(window->property("showRecent").toBool());
        auto *recent = item(window->contentItem(), "recentList");
        QVERIFY(recent);
        QTRY_COMPARE(recent->property("count").toInt(), 2);
        backend.forgetSessionText();
        QTRY_COMPARE(recent->property("count").toInt(), 0);
        backend.endLive();
        QCOMPARE(input->property("text").toString(), QString());
        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(GlideTests)
#include "glide_tests.moc"
