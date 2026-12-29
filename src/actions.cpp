#include "actions.h"
#include <QRect>
#include <QRegularExpression>
#include <QUrl>
#include <QDateTime>
#include <wayland-client.h>
#include <linux/input-event-codes.h>
#include "pointer.h"

QStringList allowedKeys() {
    return {"Tab",      "Shift+Tab", "Return",    "Escape",      "Left",      "Right",    "Up",
            "Down",     "Home",      "End",       "Page_Up",     "Page_Down", "space",    "BackSpace",
            "Ctrl+a",   "Ctrl+c",    "Ctrl+f",    "Ctrl+l",      "Ctrl+t",    "Ctrl+w",   "Ctrl+z",
            "Ctrl+s",   "Ctrl+r",    "Ctrl+plus", "Ctrl+minus",  "Ctrl+0",    "Ctrl+Tab", "Ctrl+Shift+Tab",
            "Alt+Left", "Alt+Right", "F5",        "Ctrl+Shift+t"};
}

Action Action::parse(QJsonObject o) {
    return {o["action"].toString(),
            o["value"].toString(),
            o["message"].toString().left(1000),
            {o["x"].toInt(-1), o["y"].toInt(-1)},
            o["review"].toBool(true)};
}
bool Action::valid(QSize image, const Bindings &apps, bool guide) const {
    if (name == "done")
        return !message.isEmpty();
    if (guide && name != "point")
        return false;
    if (name == "open")
        return apps.contains(value) && value != "Close window";
    if (name == "close")
        return apps.contains("Close window");
    if (name == "wait")
        return true;
    if (name == "key")
        return allowedKeys().contains(value);
    if (name == "type" || name == "fill") {
        if (value.size() > 500 || value.isEmpty())
            return false;
        for (auto c : value)
            if (!c.isPrint() && !c.isSurrogate())
                return false;
        return name == "type" || QRect(QPoint(), image).contains(pos);
    }
    if (!QRect(QPoint(), image).contains(pos))
        return false;
    if (name == "scroll")
        return QRegularExpression("^-?[1-8]$").match(value).hasMatch();
    return name == "click" || name == "point" || name == "right" || name == "double";
}
bool Action::navigation() const {
    // These operations do not depend on the pixels under a particular control.
    static const QSet<QString> keys{"Up",       "Down",      "Page_Up",        "Page_Down",  "Home",
                                    "End",      "Ctrl+Tab",  "Ctrl+Shift+Tab", "Ctrl+t",     "Ctrl+Shift+t",
                                    "Ctrl+f",   "Ctrl+l",    "Ctrl+plus",      "Ctrl+minus", "Ctrl+0",
                                    "Alt+Left", "Alt+Right", "Left",           "Right",      "Escape"};
    return name == "scroll" || (name == "key" && keys.contains(value));
}
bool Action::confirm(int mode) const {
    if (name == "point" || name == "wait")
        return false;
    if (review || mode == 0 || name == "close" || name == "type")
        return true;
    if (name == "key")
        return !QStringList{"Tab",       "Shift+Tab", "Left",   "Right",  "Up",    "Down",
                            "Page_Down", "Page_Up",   "Ctrl+f", "Ctrl+l", "Escape"}
                    .contains(value);
    return mode == 1 && name != "open" && name != "scroll";
}
QString Action::chord(const Bindings &apps) const {
    if (name == "open")
        return apps.value(value);
    if (name == "close")
        return apps.value("Close window");
    return name == "key" || name == "shortcut" ? value : QString();
}
QString Action::describe(const Bindings &apps) const {
    auto key = chord(apps);
    if (name == "shortcut")
        return message + "  ·  " + key;
    if (repetitions > 1)
        return QString("%1 × %2").arg(key).arg(repetitions);
    if (!key.isEmpty())
        return (name == "key" ? "" : name + " " + value + "  ·  ") + key;
    if (name == "type")
        return "type “" + value + "”";
    if (name == "wait")
        return name;
    return QString("%1 %2  (%3, %4)").arg(name, value).arg(pos.x()).arg(pos.y());
}
QString requestPhrase(QString text) {
    // Strip conversational framing only at the boundaries. Never search a
    // dictation, question or negated sentence for an embedded command.
    static const QRegularExpression start(
        "^(?:(?:okay|ok|now) )?(?:hey )?(?:glide )?(?:please )?(?:(?:can|could|will|would) you )?(?:please )?");
    static const QRegularExpression end("(?: please)?(?: for me)?(?: please)?$");
    auto phrase = text.toLower().replace(',', ' ').simplified();
    phrase.remove(QRegularExpression("[.!?]+$"));
    return phrase.remove(start).remove(end).trimmed();
}

bool browserWindow(const QString &app) {
    static const QRegularExpression browser(
        "(?:^|[.-])(?:chromium|chrome|firefox|librewolf|brave|vivaldi|opera|microsoft-edge|msedge|zen|floorp)(?:$|[.-])",
        QRegularExpression::CaseInsensitiveOption);
    return browser.match(app).hasMatch();
}

bool terminalWindow(const QString &app) {
    static const QRegularExpression terminal(
        "terminal|kitty|ghostty|alacritty|wezterm|org.omarchy.agent|^foot$|konsole",
        QRegularExpression::CaseInsensitiveOption);
    return terminal.match(app).hasMatch();
}

bool requestsTabClose(QString text) {
    // A named tab may need visual selection before it can be closed. Only
    // the user's own request can authorize a model-proposed close.
    static const QRegularExpression named(
        "^(?:close|shut) (?:(?!not |except |and |other )[\\p{L}0-9.-]+ ){0,5}tab$");
    return named.match(requestPhrase(text)).hasMatch();
}

bool requestsWindowClose(QString text, const QString &app) {
    static const QRegularExpression target(
        "^(?:close|quit|exit) (?:(?:my|the|this|current) )?([a-z0-9.-]+)(?: window)?$");
    auto match = target.match(requestPhrase(text));
    if (!match.hasMatch() || app.isEmpty())
        return false;
    const auto name = match.captured(1);
    const auto id = app.toLower();
    if (name == "browser")
        return browserWindow(id);
    if (name == "window" || name == "app" || name == "application")
        return true;
    return id == name || id.endsWith("." + name) || id == "google-" + name ||
           (browserWindow(id) && id.contains("." + name + ".com__"));
}

Action liveNavigation(QString text) {
    const auto phrase = requestPhrase(text);
    static const QRegularExpression scroll(
        "^(?:scroll|swipe)(?: (?:the )?page)?(?: (up|down))?"
        "(?: (?:a bit|a little|a little bit|once|more|again|one more time|twice|two times|2 times))?$");
    auto match = scroll.match(phrase);
    if (match.hasMatch()) {
        int steps = phrase.contains("little") || phrase.contains("a bit") || phrase.endsWith("once") ? 1 : 3;
        const int count = phrase.endsWith("twice") || phrase.endsWith("times") ? 2 : 1;
        return {"scroll", QString::number(match.captured(1) == "up" ? -steps : steps), {}, {}, false, count};
    }
    static const QRegularExpression closeTab(
        "^(?:close|shut) (?:(?:this|that|the|my) )?(?:(?:current|active) )?(?:browser )?tab$");
    if (closeTab.match(phrase).hasMatch())
        return {"key", "Ctrl+w", {}, {}, false};
    static const QRegularExpression count("^close (two|three|four|five|[2-5]) (?:browser )?tabs$");
    match = count.match(phrase);
    if (match.hasMatch()) {
        const QStringList numbers{"two", "three", "four", "five"};
        const auto word = match.captured(1);
        const int n = word.size() == 1 ? word.toInt() : int(numbers.indexOf(word)) + 2;
        return {"key", "Ctrl+w", {}, {}, false, n};
    }
    static const QRegularExpression allTabs("^close all (?:(?:my|the) )?(?:browser )?tabs(?: in this window)?$");
    if (allTabs.match(phrase).hasMatch())
        return {"key", "Ctrl+Shift+w", {}, {}, false};
    static const QRegularExpression restore(
        "^(?:re[ -]?open|restore) (?:the |my )?(?:last |previous )?(?:closed )?tab$");
    if (restore.match(phrase).hasMatch() || phrase == "undo close tab")
        return {"key", "Ctrl+Shift+t", {}, {}, false};
    static const QRegularExpression switchTo(
        "^(?:(?:go|switch|move|skip) to |play )?(?:the )?(next|previous) (tab|video|reel|short)$");
    match = switchTo.match(phrase);
    if (match.hasMatch()) {
        const bool next = match.captured(1) == "next";
        const bool tab = match.captured(2) == "tab";
        return {"key", tab ? (next ? "Ctrl+Tab" : "Ctrl+Shift+Tab") : (next ? "Down" : "Up"), {}, {}, false};
    }
    static const Bindings keys = {{"new tab", "Ctrl+t"},
                                  {"open new tab", "Ctrl+t"},
                                  {"open a new tab", "Ctrl+t"},
                                  {"go back", "Alt+Left"},
                                  {"go forward", "Alt+Right"},
                                  {"refresh the page", "Ctrl+r"},
                                  {"reload the page", "Ctrl+r"},
                                  {"page up", "Page_Up"},
                                  {"page down", "Page_Down"},
                                  {"scroll to the top", "Home"},
                                  {"scroll to the bottom", "End"},
                                  {"go to the top of the page", "Home"},
                                  {"go to the bottom of the page", "End"}};
    if (keys.contains(phrase))
        return {"key", keys.value(phrase), {}, {}, false};
    return {};
}

// These are direct requests from Live Control only. No model output, screen
// text or remembered conversation is ever routed through this parser.
Action liveShortcut(const QString &text) {
    const auto phrase = requestPhrase(text);
    static const QRegularExpression pointer(
        R"(^(?:(left|right|double)[ -])?click (?:here|at the cursor|where my (?:mouse|cursor|pointer) is)$)");
    auto hit = pointer.match(phrase);
    if (hit.hasMatch()) {
        const auto kind = hit.captured(1);
        return {"pointer", kind == "right" ? "right" : "click", {}, {}, false, kind == "double" ? 2 : 1};
    }
    static const Bindings keys{{"undo", "Ctrl+z"},
                               {"undo that", "Ctrl+z"},
                               {"redo", "Ctrl+Shift+z"},
                               {"redo that", "Ctrl+Shift+z"},
                               {"select all", "Ctrl+a"},
                               {"select everything", "Ctrl+a"},
                               {"copy", "Ctrl+c"},
                               {"copy that", "Ctrl+c"},
                               {"copy selection", "Ctrl+c"},
                               {"paste", "Ctrl+v"},
                               {"paste it", "Ctrl+v"},
                               {"paste that", "Ctrl+v"},
                               {"save", "Ctrl+s"},
                               {"save it", "Ctrl+s"},
                               {"save the file", "Ctrl+s"},
                               {"zoom in", "Ctrl+plus"},
                               {"zoom out", "Ctrl+minus"},
                               {"reset zoom", "Ctrl+0"},
                               {"address bar", "Ctrl+l"},
                               {"focus the address bar", "Ctrl+l"},
                               {"find on page", "Ctrl+f"},
                               {"press enter", "Return"},
                               {"hit enter", "Return"},
                               {"press escape", "Escape"},
                               {"press tab", "Tab"},
                               {"press space", "space"},
                               {"press backspace", "BackSpace"},
                               {"press the space bar", "space"},
                               {"pause the video", "space"},
                               {"play the video", "space"},
                               {"resume the video", "space"},
                               {"pause video", "space"},
                               {"resume video", "space"},
                               {"skip ahead", "Right"},
                               {"rewind", "Left"},
                               {"refresh", "Ctrl+r"},
                               {"reload", "Ctrl+r"},
                               {"back", "Alt+Left"},
                               {"forward", "Alt+Right"},
                               {"scroll to top", "Home"},
                               {"scroll to bottom", "End"}};
    if (keys.contains(phrase))
        return {"key", keys.value(phrase), {}, {}, false};
    static const Bindings audio{{"volume up", "5%+"},
                                {"turn the volume up", "5%+"},
                                {"turn it up", "5%+"},
                                {"volume down", "5%-"},
                                {"turn the volume down", "5%-"},
                                {"turn it down", "5%-"},
                                {"mute audio", "1"},
                                {"mute sound", "1"},
                                {"unmute audio", "0"},
                                {"unmute sound", "0"}};
    if (audio.contains(phrase))
        return {"volume", audio.value(phrase), {}, {}, false};
    // Preserve capitalization and punctuation in dictation. Keep searches
    // restricted to explicitly named providers and a single encoded query.
    static const QRegularExpression literal(
        R"(^(?:hey[ ,]+)?(?:glide[ ,]+)?(?:please[ ,]+)?(?:(?:can|could|will|would) you )?(?:please )?(type|dictate|find on (?:this |the )?page|google|search (?:google|you ?tube) for) (.+)$)",
        QRegularExpression::CaseInsensitiveOption);
    auto match = literal.match(text.trimmed());
    if (!match.hasMatch())
        return {};
    auto verb = match.captured(1).toLower();
    auto value = match.captured(2).trimmed();
    Action input{"type", value, {}, {}, false};
    if (!input.valid({}, {}, false))
        return {};
    if (verb == "type" || verb == "dictate")
        return input;
    value.remove(QRegularExpression("[.?!]+$"));
    if (value.isEmpty())
        return {};
    if (verb.startsWith("find"))
        return {"find", value, {}, {}, false};
    const auto url = verb.endsWith("tube for") ? "https://www.youtube.com/results?search_query="
                                               : "https://www.google.com/search?q=";
    return {"search", url + QString::fromLatin1(QUrl::toPercentEncoding(value)), {}, {}, false};
}

// Use the compositor's virtual pointer protocol. No input-device access or daemon.
namespace {
struct Pointer {
    wl_display *display = wl_display_connect(nullptr);
    zwlr_virtual_pointer_v1 *ptr = nullptr;
    Pointer() {
        if (!display)
            return;
        auto *registry = wl_display_get_registry(display);
        zwlr_virtual_pointer_manager_v1 *manager = nullptr;
        static const wl_registry_listener hooks{
            [](void *ctx, wl_registry *r, uint32_t id, const char *iface, uint32_t) {
                if (!strcmp(iface, zwlr_virtual_pointer_manager_v1_interface.name))
                    *static_cast<zwlr_virtual_pointer_manager_v1 **>(ctx) =
                        static_cast<zwlr_virtual_pointer_manager_v1 *>(
                            wl_registry_bind(r, id, &zwlr_virtual_pointer_manager_v1_interface, 1));
            },
            [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(registry, &hooks, &manager);
        wl_display_roundtrip(display);
        if (manager) {
            ptr = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(manager, nullptr);
            zwlr_virtual_pointer_manager_v1_destroy(manager);
        }
        wl_registry_destroy(registry);
        wl_display_roundtrip(display);
    }
    ~Pointer() {
        if (ptr)
            zwlr_virtual_pointer_v1_destroy(ptr);
        if (display)
            wl_display_disconnect(display);
    }
};
} // namespace

bool pointerEvent(QString action, int scroll) {
    static Pointer pointer;
    auto *v = pointer.ptr;
    if (!v)
        return false;
    uint32_t t = QDateTime::currentMSecsSinceEpoch();
    if (action == "init")
        return true;
    if (action == "scroll") {
        zwlr_virtual_pointer_v1_axis_source(v, WL_POINTER_AXIS_SOURCE_WHEEL);
        zwlr_virtual_pointer_v1_axis_discrete(v, t, WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(15 * scroll),
                                              scroll);
    } else {
        int button = action == "right" ? BTN_RIGHT : BTN_LEFT;
        zwlr_virtual_pointer_v1_button(v, t, button, WL_POINTER_BUTTON_STATE_PRESSED);
        zwlr_virtual_pointer_v1_frame(v);
        zwlr_virtual_pointer_v1_button(v, t + 1, button, WL_POINTER_BUTTON_STATE_RELEASED);
    }
    zwlr_virtual_pointer_v1_frame(v);
    return wl_display_roundtrip(pointer.display) >= 0;
}
