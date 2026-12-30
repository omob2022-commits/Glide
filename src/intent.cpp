#include "intent.h"
#include <QRegularExpression>
#include <QSet>

namespace {
const QStringList units{"zero",     "one",     "two",     "three",     "four",     "five",    "six",
                        "seven",    "eight",   "nine",    "ten",       "eleven",   "twelve",  "thirteen",
                        "fourteen", "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
const QStringList tens{"", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
const QString number = "(?:[0-9]+(?:\\.[0-9]+)?|(?:one )?hundred|(?:" + tens.mid(2).join('|') +
                       ")(?:[ -](?:" + units.mid(1, 9).join('|') + "))?|" + units.join('|') +
                       "|a couple(?: of)?|a|an)";

double amount(QString s) {
    if (s.isEmpty() || s == "an" || s == "a")
        return 1;
    if (s.startsWith("a couple"))
        return 2;
    if (s.endsWith("hundred"))
        return 100;
    if (s.front().isDigit())
        return s.toDouble();
    s.replace('-', ' ');
    const int base = tens.indexOf(s.section(' ', 0, 0));
    if (base > 0)
        return base * 10 + qMax(0, units.indexOf(s.section(' ', 1)));
    return units.indexOf(s);
}

int millis(const QString &value, const QString &unit) {
    const double ms = amount(value) * (unit.startsWith("min") ? 60000 : unit.startsWith("s") ? 1000 : 1);
    return ms >= 100 && ms <= 600000 ? qRound(ms) : 0;
}

// The language model chooses an operation, never a shell command, arbitrary
// binding, or text to reparse as a spoken instruction.
const QMap<QString, QString> keys{{"close_tab", "Ctrl+w"},
                                  {"restore_tab", "Ctrl+Shift+t"},
                                  {"new_tab", "Ctrl+t"},
                                  {"next_tab", "Ctrl+Tab"},
                                  {"previous_tab", "Ctrl+Shift+Tab"},
                                  {"back", "Alt+Left"},
                                  {"forward", "Alt+Right"},
                                  {"refresh", "Ctrl+r"},
                                  {"zoom_in", "Ctrl+plus"},
                                  {"zoom_out", "Ctrl+minus"},
                                  {"page_up", "Page_Up"},
                                  {"page_down", "Page_Down"},
                                  {"top", "Home"},
                                  {"bottom", "End"},
                                  {"next_video", "Down"},
                                  {"previous_video", "Up"},
                                  {"play_pause", "space"},
                                  {"arrow_left", "Left"},
                                  {"arrow_right", "Right"},
                                  {"arrow_up", "Up"},
                                  {"arrow_down", "Down"},
                                  {"escape", "Escape"},
                                  {"tab_key", "Tab"}};
} // namespace

QStringList intentNames() {
    return keys.keys() + QStringList{"close_window",      "scroll_up", "scroll_down", "small_scroll_up",
                                     "small_scroll_down", "screen",    "clarify"};
}
Action intentAction(const QString &name) {
    if (name == "close_window")
        return {"close", {}, {}, {}, false};
    if (keys.contains(name))
        return {"key", keys.value(name), {}, {}, false};
    if (name == "scroll_up" || name == "scroll_down" || name == "small_scroll_up" || name == "small_scroll_down") {
        const int steps = name.startsWith("small") ? 1 : 3;
        return {"scroll", QString::number(name.endsWith("up") ? -steps : steps), {}, {}, false};
    }
    return {};
}

bool canRepeat(const Action &a) {
    static const QSet<QString> repeatKeys{
        "Up",        "Down",      "Left",           "Right",        "Page_Up",    "Page_Down", "Tab",
        "Shift+Tab", "Ctrl+Tab",  "Ctrl+Shift+Tab", "Ctrl+plus",    "Ctrl+minus", "Ctrl+t",    "Ctrl+Shift+t",
        "Alt+Left",  "Alt+Right", "Ctrl+z",         "Ctrl+Shift+z", "space"};
    return (a.name == "key" && repeatKeys.contains(a.value)) || a.name == "scroll" || a.name == "click" ||
           a.name == "pointer" || (a.name == "volume" && a.value.startsWith("5%"));
}

bool nonCommand(const QString &text) {
    static const QRegularExpression excluded(
        R"((?:\b(?:don['’]?t|not|never|instead of|except|unless|if(?! you can\b)|should i)\b|^(?:how|what|why|when|where|which|explain|tell me|read|type|dictate|say|imagine|describe|is it|can i|could i|will i|would i|is there)\b))");
    return excluded.match(requestPhrase(text)).hasMatch();
}

SpokenRequest SpokenRequest::parse(const QString &text) {
    SpokenRequest result;
    auto &s = result.command;
    s = requestPhrase(text);
    if (nonCommand(text) || s.isEmpty() || s.startsWith("google ") || s.startsWith("search ") ||
        s.startsWith("find on "))
        return result;

    // Remove conversational framing only at the edges of a request.
    static const QRegularExpression opening(
        R"(^(?:(?:um|uh|hey|okay|ok|glide|please|just|now|actually|go ahead and|can we|could we|(?:would you )?mind|i (?:want|need|would like) you to|i['’]d like you to|(?:can|could|would|will) you(?: just)?|let['’]?s) )+)");
    static const QRegularExpression closing(R"((?: (?:please|for me|thanks|thank you|right now|if you can))+$)");
    s.remove(opening).remove(closing);
    s.replace(QRegularExpression("^(scroll|swip|clos|shutt|mov|go|click|press)ing\\b"), "\\1");
    s.replace(QRegularExpression("^(swip|clos|mov)\\b"), "\\1e");
    s.replace(QRegularExpression("^shutt\\b"), "shut");

    // Parse cadence and count independently so either may come first.
    static const QString timeUnit = "(milliseconds?|ms|seconds?|secs?|s|minutes?|mins?)";
    static const QRegularExpression every("\\b(?:(?:(?:once|one time|1 time) )?(?:every|each) (?:(" + number +
                                          ") ?)?|(?:once|one time|1 time) (?:a|per) )" + timeUnit + "\\b");
    static const QRegularExpression apart("\\b(" + number + ") ?" + timeUnit + " apart\\b");
    static const QRegularExpression duration("\\bfor (?:the next )?(" + number + ") ?" + timeUnit + "\\b");
    static const QRegularExpression times("\\b(?:(once|twice|thrice)|(" + number +
                                          ") (?:more |consecutive )?times?|([0-9]+)x|x([0-9]+))\\b");
    static const QRegularExpression counted("\\b(" + number + ") (?:more )?(clicks|swipes|scrolls|taps)\\b");
    static const QRegularExpression ambiguous(
        R"(\b(?:and then|then|until|except|unless|after that|before that)\b)");
    if (ambiguous.match(s).hasMatch())
        return result;
    auto cadence = every.match(s);
    if (!cadence.hasMatch())
        cadence = apart.match(s);
    int durationMs = 0;
    if (cadence.hasMatch()) {
        result.intervalMs = millis(cadence.captured(1), cadence.captured(2));
        s.remove(cadence.capturedStart(), cadence.capturedLength());
        auto length = duration.match(s);
        if (length.hasMatch()) {
            durationMs = millis(length.captured(1), length.captured(2));
            s.remove(length.capturedStart(), length.capturedLength());
        }
        if (!result.intervalMs || result.intervalMs > 60000 || (length.hasMatch() && !durationMs))
            result.invalid = true;
    }
    s = s.simplified();
    // Bare counts refer to navigation only. Never interpret "another two"
    // as permission to click twice, undo twice or create more tabs.
    static const QRegularExpression extra("^(?:another (" + number + ")|(" + number +
                                          ") more)(?: (steps?|tabs?|videos?|pages?|notches?))?$");
    const auto more = extra.match(s);
    if (more.hasMatch()) {
        const auto noun = more.captured(3);
        if (noun.startsWith("tab"))
            result.topic = "tabs";
        else if (noun.startsWith("video"))
            result.topic = "arrows";
        else if (noun.startsWith("page"))
            result.topic = "pages";
        s = more.captured(1) + more.captured(2) + " more times";
        result.adjustment = Further;
    }
    // Interpret counted nouns such as "five clicks here" as one repeated input.
    auto noun = counted.match(s);
    if (noun.hasMatch()) {
        const auto verb = noun.captured(2).chopped(1);
        s.replace(noun.capturedStart(), noun.capturedLength(), verb + " " + noun.captured(1) + " times");
        s.remove(QRegularExpression("^(?:give me|do|make) "));
    }
    auto count = times.match(s);
    if (count.hasMatch()) {
        const auto keyword = count.captured(1);
        double n = keyword == "once"     ? 1
                   : keyword == "twice"  ? 2
                   : keyword == "thrice" ? 3
                                         : amount(count.captured(2) + count.captured(3) + count.captured(4));
        if (!(n >= 1 && n <= 100) || n != int(n))
            result.invalid = true;
        else
            result.count = int(n);
        s.remove(count.capturedStart(), count.capturedLength());
        if (times.match(s).hasMatch())
            result.invalid = true;
    }
    if (durationMs && result.intervalMs) {
        const int n = (durationMs + result.intervalMs - 1) / result.intervalMs;
        if (count.hasMatch() && result.count != n)
            result.invalid = true;
        result.count = n;
    } else if (cadence.hasMatch() && !count.hasMatch())
        result.invalid = true;
    result.scheduled = count.hasMatch() || cadence.hasMatch();
    if (result.count > 100 || (result.count - 1) * result.intervalMs > 600000)
        result.invalid = true;
    if (result.scheduled) {
        s = s.simplified();
        s.remove(QRegularExpression("^(?:repeat |do this |do that )?(?:the following )?[:,-] *"));
        s.remove(QRegularExpression("(?:^| )(?:for|another|a total of|for a total of)$"));
        s.remove(closing);
        s = s.simplified();
    }
    static const QRegularExpression again(
        R"(^(?:(?:do|repeat) (?:it|that|this|the same(?: thing)?|the last (?:one|action|command))|again|repeat|same again|one more|more|do it again|do that again|keep going)(?: again)?$)");
    result.again = again.match(s).hasMatch() || (result.scheduled && s.isEmpty());
    static const QRegularExpression resume(
        R"(^(?:(?:go |get )?back to |keep |continue |resume |repeat (?:the )?|do (?:the )?|reverse (?:the )?|undo (?:the )?)(?:that |the )?(scroll(?:ing)?|swiping|zoom(?:ing)?|volume(?: change)?|switching tabs|tab switching|changing tabs|paging|skipping videos|video navigation)(?: again| like before| as before| in the same direction| (?:in )?the other (?:way|direction))?$)");
    const auto named = resume.match(s);
    if (named.hasMatch()) {
        const auto kind = named.captured(1);
        if (kind.contains("tab"))
            result.topic = "tabs";
        else if (kind.contains("video"))
            result.topic = "arrows";
        else if (kind.startsWith("zoom"))
            result.topic = "zoom";
        else if (kind.startsWith("volume"))
            result.topic = "volume";
        else
            result.topic = kind == "paging" ? "pages" : "scroll";
        result.adjustment =
            s.startsWith("reverse") || s.startsWith("undo") || s.contains("other ") ? Reverse : Further;
        result.again = true;
    }
    static const QRegularExpression distance(
        R"(^(?:(?:go|move|scroll|take me) )?(?:a lot|much|way|quite a bit|a good bit) (?:more|further|farther)(?: (?:in )?the other way)?$)");
    if (distance.match(s).hasMatch()) {
        result.topic = "scroll";
        result.larger = true;
        result.adjustment = s.endsWith("other way") ? Reverse : Further;
        result.again = true;
    }
    if (s == "next" || s == "next one" || s == "previous" || s == "previous one") {
        result.adjustment = s.startsWith("next") ? Down : Up;
        result.again = true;
    }
    // Directional corrections require a matching previous navigation operation.
    // "A bit more" after a click must never click again.
    static const QRegularExpression direction(
        R"(^(?:no |sorry |wait )?(?:i meant |i mean |actually |make that )?(?:go |move |take me |do that |do it |same but |back )?(?:(a little(?: bit)?|a bit|slightly|a touch|one notch) )?(?:in )?(?:the )?(other (?:way|direction)|opposite (?:way|direction)|reverse(?: it| that)?|more|further|farther|same (?:way|direction)|up|down)(?: (a little(?: bit)?|a bit|slightly|a touch|one notch))?(?: instead)?$)");
    auto d = direction.match(s);
    if (d.hasMatch()) {
        const auto word = d.captured(2);
        // Standalone "go down" and "move up a bit" already specify a scroll.
        if ((word != "up" && word != "down") || result.direct().name.isEmpty()) {
            if (word == "up" || word == "down")
                result.adjustment = word == "up" ? Up : Down;
            else if (word == "more" || word == "further" || word == "farther" || word.startsWith("same"))
                result.adjustment = Further;
            else
                result.adjustment = Reverse;
            result.small = !d.captured(1).isEmpty() || !d.captured(3).isEmpty();
            result.again = true;
        }
    }
    return result;
}

Action SpokenRequest::followUp(Action last) const {
    if (adjustment == None)
        return last;
    auto positive = [this](bool wasPositive) {
        return adjustment == Down || (adjustment == Further && wasPositive) ||
               (adjustment == Reverse && !wasPositive);
    };
    last.repetitions = 1;
    if (last.name == "scroll") {
        const int steps = last.value.toInt();
        const int distance = small ? 1 : larger ? qMin(8, qAbs(steps) * 2) : qAbs(steps);
        last.value = QString::number((positive(steps > 0) ? 1 : -1) * distance);
        return last;
    }
    if (last.name == "volume" && last.value.startsWith("5%")) {
        if (adjustment == Up || adjustment == Down)
            last.value = adjustment == Up ? "5%+" : "5%-";
        else if (adjustment == Reverse)
            last.value = last.value == "5%+" ? "5%-" : "5%+";
        return last;
    }
    if (last.name != "key")
        return {};
    static const QMap<QString, QString> pairs{{"Up", "Down"},
                                              {"Page_Up", "Page_Down"},
                                              {"Left", "Right"},
                                              {"Ctrl+Shift+Tab", "Ctrl+Tab"},
                                              {"Alt+Left", "Alt+Right"},
                                              {"Ctrl+minus", "Ctrl+plus"}};
    for (auto it = pairs.cbegin(); it != pairs.cend(); ++it) {
        if (last.value != it.key() && last.value != it.value())
            continue;
        if ((adjustment == Up || adjustment == Down) && it.key() != "Up" && it.key() != "Page_Up" &&
            !command.startsWith("next") && !command.startsWith("previous"))
            return {};
        last.value = positive(last.value == it.value()) ? it.value() : it.key();
        return last;
    }
    return {};
}

Action SpokenRequest::direct() const {
    if (again || invalid || nonCommand(command))
        return {};
    const auto &s = command;
    static const QRegularExpression arrow(
        R"(^(?:(?:hit|press|tap) (?:the )?)?(up|down|left|right)(?: arrow(?: key)?| key)$)");
    auto key = arrow.match(s);
    if (key.hasMatch())
        return intentAction("arrow_" + key.captured(1));
    static const QRegularExpression dismiss(
        R"(^(?:close(?: out of)?|shut(?: down)?|quit|exit(?: out of)?|dismiss|get rid of|drop|ditch|x out of) (?:(?:the|my|this|that) )?(?:(?:current|active|focused|open|frontmost) )?(?:browser )?(tab|window|app|application)(?: i['’]?m (?:on|in)| (?:down|out)| (?:i['’]?m )?using)?$)");
    auto closing = dismiss.match(s);
    if (closing.hasMatch())
        return intentAction(closing.captured(1) == "tab" ? "close_tab" : "close_window");
    static const QRegularExpression move(
        R"(^(?:scroll|swipe|move|go|head|take me|page|slide|nudge)(?: (?:me|us|it|this|the|the page|this page|the screen|the feed))?(?: (?:a little(?: bit)?|a bit|a little further|a bit further|further|farther|more|some more))? (up|down)(?: (?:the page|this page|the feed|the screen|a little(?: bit)?|a bit|a little further|a bit further|some more|more|further|farther|a notch))?$)");
    auto direction = move.match(s);
    if (direction.hasMatch() && !s.startsWith("page ")) {
        const bool little =
            s.contains("little") || s.contains("a bit") || s.contains("notch") || s.startsWith("nudge");
        return intentAction((little ? "small_scroll_" : "scroll_") + direction.captured(1));
    }
    auto a = liveNavigation(s);
    if (a.name.isEmpty() && !s.startsWith("type ") && !s.startsWith("dictate "))
        a = liveShortcut(s);
    if (a.name == "type" || a.name == "find" || a.name == "search")
        return {};
    return a;
}

bool SpokenRequest::needsIntent() const {
    // This is a routing hint only. Other wording still reaches the visual
    // planner, which can request a text-only interpretation as well.
    static const QRegularExpression desktop(
        R"(\b(?:tabs?|window|app|browser|scroll|swipe|page|further|farther|feed|video|reel|zoom|previous|next|dismiss|quit|close|shut|exit|ditch|rid of|done with|out of|outta|go back|take me back|out of my way)\b)");
    static const QRegularExpression visual(
        R"(\b(?:click|look|find|read|write|until|then|button|type|search|open|where|why|how|explain)\b)");
    return !nonCommand(command) && !again && command.size() < 190 && desktop.match(command).hasMatch() &&
           !visual.match(command).hasMatch() && !requestsTabClose(command);
}

bool SpokenRequest::mayAdjust() const {
    // A hint to try the small text request first. A match never selects an input.
    static const QRegularExpression relative(
        R"(\b(?:overshot|too (?:much|far|little)|back (?:up|a|some)|farther|further|bit more|tad|more of|past it|keep (?:it|moving|going)|other way|opposite|reverse|direction|undo the last|a touch|a notch|went by|missed it|little less)\b)");
    static const QRegularExpression unrelated(
        R"(\b(?:click|close|shut|type|delete|open|find|search|write|read|then|until|button|explain)\b)");
    return !again && !invalid && command.size() < 160 && !nonCommand(command) &&
           relative.match(command).hasMatch() && !unrelated.match(command).hasMatch();
}

QString navigationLabel(const Action &a) {
    if (a.name == "scroll")
        return a.value.toInt() < 0 ? "scroll_up" : "scroll_down";
    if (a.name == "volume" && a.value.startsWith("5%"))
        return a.value.endsWith('+') ? "volume_up" : "volume_down";
    if (a.name != "key")
        return {};
    for (const auto key : {"arrow_up", "arrow_down", "arrow_left", "arrow_right", "page_up", "page_down", "zoom_in",
                           "zoom_out", "next_tab", "previous_tab", "back", "forward"})
        if (keys.value(key) == a.value)
            return key;
    return {};
}

QString navigationTopic(const Action &a) {
    const auto label = navigationLabel(a);
    if (label.startsWith("scroll_"))
        return "scroll";
    if (label.startsWith("volume_"))
        return "volume";
    if (label.startsWith("zoom_"))
        return "zoom";
    if (label.startsWith("page_"))
        return "pages";
    if (label.startsWith("arrow_"))
        return "arrows";
    if (label.endsWith("_tab"))
        return "tabs";
    if (label == "back" || label == "forward")
        return "history";
    return {};
}

bool answerFollowUp(const QString &text) {
    static const QRegularExpression rewrite(
        R"(^(?:(?:rephrase|translate|rewrite|summari[sz]e|expand on|simplify|shorten|elaborate on|explain) (?:that|it|your (?:last )?(?:answer|reply|response)|the (?:first|second|third|last) (?:one|option|step|point))|make (?:that|it|your (?:answer|reply)) (?:shorter|simpler|clearer|more detailed|more concise)|say (?:that|it) (?:in|another way)|put (?:that|it) (?:in|into)|give me (?:an example|more detail)|what (?:about|was) the (?:first|second|third|last) (?:one|option|step|point))\b)");
    return rewrite.match(requestPhrase(text)).hasMatch();
}
