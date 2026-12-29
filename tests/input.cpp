// Manual test only. Run under Hyprland with a disposable calculator.
#include "actions.h"
#include <QCoreApplication>
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QString mode = app.arguments().value(1);
    if (mode == "calculator")
        return !sendKey("Super+Shift+q");
    if (mode == "close")
        return !sendKey("Super+w");
    if (mode == "live")
        return !sendKey("Super+Shift+z");
    if (mode == "toggle")
        return !sendKey("Super+Shift+g");
    if (mode == "stop")
        return !sendKey("Super+Alt+Escape");
    if (mode == "approve")
        return !sendKey("Ctrl+Return");
    return 1;
}
