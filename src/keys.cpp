#include "bindings.h"
#include <QTemporaryFile>
#include <QDateTime>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>
#include "keyboard.h"

namespace {
// Resolve the same physical layout for discovery, diagnostics and Wayland.
// Constructing this map does not connect to the compositor or create a device.
struct Layout {
    xkb_context *ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
    xkb_keymap *map = nullptr;
    QMap<xkb_keysym_t, xkb_keycode_t> codes;
    Layout() {
        xkb_rule_names names{};
        names.layout = "us";
        if (ctx)
            map = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
        if (map)
            for (auto code = xkb_keymap_min_keycode(map); code <= xkb_keymap_max_keycode(map); ++code) {
                const xkb_keysym_t *syms = nullptr;
                if (xkb_keymap_key_get_syms_by_level(map, code, 0, 0, &syms) == 1 && !codes.contains(syms[0]))
                    codes.insert(syms[0], code);
            }
    }
    ~Layout() {
        if (map)
            xkb_keymap_unref(map);
        if (ctx)
            xkb_context_unref(ctx);
    }
};
Layout &layout() {
    static Layout value;
    return value;
}
struct Keyboard {
    wl_display *display = wl_display_connect(nullptr);
    wl_registry *registry = nullptr;
    wl_seat *seat = nullptr;
    zwp_virtual_keyboard_manager_v1 *manager = nullptr;
    zwp_virtual_keyboard_v1 *keyboard = nullptr;
    xkb_keymap *map = layout().map;
    ~Keyboard() {
        if (keyboard)
            zwp_virtual_keyboard_v1_destroy(keyboard);
        if (manager)
            zwp_virtual_keyboard_manager_v1_destroy(manager);
        if (seat)
            wl_seat_destroy(seat);
        if (registry)
            wl_registry_destroy(registry);
        if (display)
            wl_display_disconnect(display);
    }
    bool init() {
        if (!display || !map)
            return false;
        registry = wl_display_get_registry(display);
        static const wl_registry_listener hooks{
            [](void *ctx, wl_registry *r, uint32_t id, const char *iface, uint32_t) {
                auto &k = *static_cast<Keyboard *>(ctx);
                if (!strcmp(iface, wl_seat_interface.name) && !k.seat)
                    k.seat = static_cast<wl_seat *>(wl_registry_bind(r, id, &wl_seat_interface, 1));
                if (!strcmp(iface, zwp_virtual_keyboard_manager_v1_interface.name))
                    k.manager = static_cast<zwp_virtual_keyboard_manager_v1 *>(
                        wl_registry_bind(r, id, &zwp_virtual_keyboard_manager_v1_interface, 1));
            },
            [](void *, wl_registry *, uint32_t) {}};
        wl_registry_add_listener(registry, &hooks, this);
        if (wl_display_roundtrip(display) < 0 || !manager || !seat)
            return false;
        keyboard = zwp_virtual_keyboard_manager_v1_create_virtual_keyboard(manager, seat);
        char *s = xkb_keymap_get_as_string(map, XKB_KEYMAP_FORMAT_TEXT_V1);
        if (!s)
            return false;
        QByteArray layout(s, int(strlen(s)) + 1);
        free(s);
        QTemporaryFile file;
        if (!file.open() || file.write(layout) != layout.size() || !file.flush() || !file.seek(0))
            return false;
        zwp_virtual_keyboard_v1_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, file.handle(), layout.size());
        return wl_display_roundtrip(display) >= 0;
    }
};
Keyboard &device() {
    static Keyboard keyboard;
    return keyboard;
}
} // namespace

QString keyboardSymbol(QString key, int keycode) {
    auto &layoutMap = layout();
    if (!layoutMap.map)
        return {};
    xkb_keysym_t sym;
    if (keycode) {
        if (keycode < 9 || keycode > 255)
            return {};
        const xkb_keysym_t *syms = nullptr;
        if (xkb_keymap_key_get_syms_by_level(layoutMap.map, keycode, 0, 0, &syms) != 1)
            return {};
        sym = syms[0];
        if (layoutMap.codes.value(sym) != static_cast<xkb_keycode_t>(keycode))
            return QString("code:%1").arg(keycode);
    } else {
        if (key.isEmpty() || key.contains(QChar::Null))
            return {};
        sym = xkb_keysym_from_name(key.toLatin1(), XKB_KEYSYM_CASE_INSENSITIVE);
        if (!layoutMap.codes.contains(sym))
            return {};
    }
    char name[100];
    if (sym == XKB_KEY_NoSymbol || xkb_keysym_get_name(sym, name, sizeof(name)) <= 0)
        return {};
    return QString::fromLatin1(name);
}

bool prepareKeyboard() {
    // Bind before the first request. Chromium needs time to register a new
    // keyboard on a seat with no hardware keyboard. Never retry a close key.
    static const bool ready = device().init();
    return ready;
}

// Hyprland resolves shortcuts by physical key position. wtype uses a synthetic
// map for text, so its keycodes don't reliably match compositor shortcuts.
bool sendKey(const QString &chord) {
    if (!prepareKeyboard())
        return false;
    auto &k = device();
    QStringList parts = chord.split('+');
    const auto key = parts.takeLast();
    auto sym = xkb_keysym_from_name(key.toLatin1(), XKB_KEYSYM_NO_FLAGS);
    int mods = 0;
    for (auto mod : parts) {
        if (mod == "Shift")
            mods |= 1;
        else if (mod == "Ctrl")
            mods |= 4;
        else if (mod == "Alt")
            mods |= 8;
        else if (mod == "Super")
            mods |= 64;
        else
            return false;
    }
    auto press = [&](xkb_keycode_t code, int level) {
        uint32_t t = QDateTime::currentMSecsSinceEpoch();
        zwp_virtual_keyboard_v1_modifiers(k.keyboard, mods | level, 0, 0, 0);
        zwp_virtual_keyboard_v1_key(k.keyboard, t, code - 8, WL_KEYBOARD_KEY_STATE_PRESSED);
        zwp_virtual_keyboard_v1_key(k.keyboard, t + 1, code - 8, WL_KEYBOARD_KEY_STATE_RELEASED);
        zwp_virtual_keyboard_v1_modifiers(k.keyboard, 0, 0, 0, 0);
        return wl_display_roundtrip(k.display) >= 0;
    };
    if (key.startsWith("code:")) {
        const auto code = key.mid(5).toUInt();
        return code >= 9 && code <= 255 && press(code, 0);
    }
    if (sym == XKB_KEY_NoSymbol)
        return false;
    if (layout().codes.contains(sym))
        return press(layout().codes.value(sym), 0);
    for (xkb_keycode_t code = 8; code <= xkb_keymap_max_keycode(k.map); code++) {
        for (int level = 0; level <= 1; level++) {
            const xkb_keysym_t *syms = nullptr;
            if (xkb_keymap_key_get_syms_by_level(k.map, code, 0, level, &syms) != 1 || syms[0] != sym)
                continue;
            return press(code, level);
        }
    }
    return false;
}
