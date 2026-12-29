#include "focus.h"

namespace {
QString workspace(const QJsonObject &ws) {
    return ws["name"].toString(ws["address"].toString());
}
} // namespace

Focus Focus::resolve(const QJsonObject &window, const QJsonArray &monitors) {
    QJsonObject display;
    for (const auto &value : monitors) {
        const auto m = value.toObject();
        if (m["solitaryBlockedBy"].toArray().contains("LOCK")) {
            Focus locked;
            locked.kind = Locked;
            return locked;
        }
        if (m["focused"].toBool(monitors.size() == 1))
            display = m;
    }
    const double scale = display["scale"].toDouble(1);
    QSize pixels(display["width"].toInt(), display["height"].toInt());
    if (scale <= 0 || pixels.isEmpty() || !display["dpmsStatus"].toBool(true))
        return {};
    if (display["transform"].toInt() % 2)
        pixels.transpose();
    const QRect monitor(QPoint(display["x"].toInt(), display["y"].toInt()), pixels / scale);
    const auto normal = workspace(display["activeWorkspace"].toObject());
    const auto special = workspace(display["specialWorkspace"].toObject());
    const auto ws = workspace(window["workspace"].toObject());
    const bool wrongSpace = !ws.isEmpty() && !normal.isEmpty() && ws != (special.isEmpty() ? normal : special) &&
                            !window["pinned"].toBool();
    const auto address = window["address"].toString();
    // Hyprland can temporarily report {} when a layer has keyboard focus, or
    // retain the last special-workspace window after the overlay has closed.
    if (address.isEmpty() || address == "0x0" || wrongSpace || window["hidden"].toBool() ||
        !window["mapped"].toBool(true) || !window["visible"].toBool(true) ||
        window["monitor"].toInt(display["id"].toInt()) != display["id"].toInt()) {
        QString output = display["name"].toString();
        if (output.isEmpty() || normal.isEmpty())
            return {};
        return {Desktop, "desktop/" + output + "/" + normal + "/" + special, output, {}, monitor, 0, monitor};
    }
    const auto at = window["at"].toArray(), size = window["size"].toArray();
    if (at.size() != 2 || size.size() != 2)
        return {};
    const QRect rect(at[0].toInt(), at[1].toInt(), size[0].toInt(), size[1].toInt());
    if (rect.isEmpty() || !monitor.contains(rect))
        return {};
    return {Window, address, window["class"].toString(), window["title"].toString(), rect, window["pid"].toInt(),
            monitor};
}
