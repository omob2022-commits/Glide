// Glide is a single per-session layer surface.
#include <LayerShellQt/Window>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QDir>
#include <cstdio>

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRunnable>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
    const QByteArray command = argc > 1 ? argv[1] : "--toggle";
    if (command == "--help" || command == "--version") {
        puts("Glide " GLIDE_VERSION
             "  [--toggle | --voice | --warm | --mute | --pause-sharing | --interrupt | --clear | --stop | --quit | --shortcuts | --resolve phrase]");
        return 0;
    }
    if (command == "--shortcuts" || command == "--resolve") {
        QCoreApplication app(argc, argv);
        return inspectShortcuts(command == "--resolve", app.arguments().mid(2).join(' '));
    }
    bool preview = qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT");

    QString path = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + "/glide.sock";
    if (!preview) {
        QLocalSocket client;
        client.connectToServer(path);
        if (client.waitForConnected(250)) {
            client.write(command + "\n");
            client.waitForBytesWritten(500);
            return 0;
        }
        if (command != "--toggle" && command != "--voice" && command != "--warm")
            return 0;
    }
    QGuiApplication app(argc, argv);
    QLocalServer ipc;
    if (!preview) {
        ipc.setSocketOptions(QLocalServer::UserAccessOption);
        if (!ipc.listen(path)) {
            if (ipc.serverError() != QAbstractSocket::AddressInUseError)
                return 1;
            QLocalSocket test;
            test.connectToServer(path);
            if (test.waitForConnected(250))
                return 0;
            QLocalServer::removeServer(path);
            if (!ipc.listen(path))
                return 1;
        }
    }
    app.setApplicationName("glide");
    app.setApplicationVersion(GLIDE_VERSION);

    // Matches the window to glide.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("glide");
    app.setWindowIcon(QIcon::fromTheme("glide", QIcon(":/glide.svg")));

    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Backend backend;

    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    QObject::connect(&backend, &Backend::afterFrame, window, [window, &backend](std::function<void()> job) {
        // A frame already in flight may still have the old input mask and
        // chat. Wait for the next scene sync before waiting for its swap.
        window->scheduleRenderJob(QRunnable::create([window, &backend, job] {
                                      QObject::connect(
                                          window, &QQuickWindow::frameSwapped, &backend, job,
                                          Qt::ConnectionType(Qt::QueuedConnection | Qt::SingleShotConnection));
                                  }),
                                  QQuickWindow::AfterSynchronizingStage);
        window->update();
    });
    if (preview && qEnvironmentVariableIsSet("GLIDE_LOOK_SHORTCUTS")) {
        QJsonArray sample;
        for (const auto &name : {"Browser", "Calculator", "File manager", "Notes", "Music", "Editor"}) {
            sample.append(QJsonObject{
                {"description", name}, {"dispatcher", "exec"}, {"modmask", 65}, {"key", QString(name).left(1)}});
        }
        backend.readBindings(sample);
    }
    if (preview && qEnvironmentVariableIsSet("GLIDE_LOOK_LIVE")) {
        backend.live = true;
        backend.panel = qEnvironmentVariable("GLIDE_LOOK_LIVE") == "panel";
        backend.transcript = "Where do I change the font size?";
        backend.reply =
            "Open Settings and choose Appearance. The font size control is just below the theme picker.";
        backend.recent = {QVariantMap{{"prompt", backend.transcript}, {"answer", backend.reply}},
                          QVariantMap{{"prompt", "A little further down, please."}, {"answer", "Scrolled down"}}};
        backend.watching = true;
        emit backend.changed();
    }
    if (app.platformName() == "wayland") {
        using Layer = LayerShellQt::Window;
        auto *shell = Layer::get(window);
        shell->setScope("glide");
        shell->setActivateOnShow(false);
        shell->setWantsToBeOnActiveScreen(true);
        shell->setLayer(Layer::LayerOverlay);
        shell->setExclusiveZone(-1);
        shell->setMargins(QMargins(0, 48, 0, 38));
        auto update = [&backend, shell, window] {
            Layer::Anchors anchors = backend.prefs["top"].toBool() ? Layer::AnchorTop : Layer::AnchorBottom;
            const bool passive = backend.live && !backend.panel;
            if (passive)
                anchors |= Layer::AnchorRight;
            if (shell->anchors() != anchors)
                shell->setAnchors(anchors);
            const QMargins margins(0, 48, passive ? 24 : 0, 38);
            if (shell->margins() != margins)
                shell->setMargins(margins);
            auto keyboard =
                backend.editing() ? Layer::KeyboardInteractivityExclusive : Layer::KeyboardInteractivityNone;
            if (shell->keyboardInteractivity() != keyboard)
                shell->setKeyboardInteractivity(keyboard);
            QRegion mask;
            if (backend.transparent || (backend.live && !backend.panel)) {
                // A nonempty off-surface mask represents a fully click-through layer.
                mask = QRegion(-2, -2, 1, 1);
                if (!backend.transparent && !backend.cleared &&
                    (!backend.reply.isEmpty() ||
                     (backend.prefs["captions"].toBool() && !backend.transcript.isEmpty())))
                    mask = QRegion(window->property("clearRect").toRect());
            }
            if (window->mask() != mask)
                window->setMask(mask);
        };
        QObject::connect(&backend, &Backend::changed, window, update);
        update();
    }
    QObject::connect(&backend, &Backend::dismiss, window, &QWindow::hide);
    if (!preview && command == "--voice")
        backend.toggleLive();
    if (command != "--warm" || preview)
        window->show();
    if (!preview) {
        auto receive = [&](QByteArray msg) {
            if (msg == "--warm") {
                backend.warmSpeech();
            } else if (msg == "--stop") {
                window->hide();
                backend.stop();
            } else if (msg == "--quit") {
                backend.stop();
                app.quit();
            } else if (msg == "--voice") {
                backend.toggleLive();
                if (backend.live)
                    window->show();
            } else if (msg == "--mute") {
                backend.mute();
            } else if (msg == "--pause-sharing") {
                backend.pauseSharing();
            } else if (msg == "--clear") {
                backend.clearText();
            } else if (msg == "--interrupt") {
                backend.cancelTurn();
            } else if (msg == "--toggle") {
                if (backend.live)
                    backend.controls();
                else if (window->isVisible() && backend.phase == "idle")
                    window->hide();
                else {
                    if (backend.phase != "idle")
                        backend.interrupt();
                    window->show();
                    QMetaObject::invokeMethod(window, "showInput");
                    backend.refresh();
                }
            }
        };
        QObject::connect(&ipc, &QLocalServer::newConnection, &app, [&ipc, receive] {
            while (auto *socket = ipc.nextPendingConnection()) {
                auto read = [socket, receive] {
                    if (socket->canReadLine())
                        receive(socket->readLine(64).trimmed());
                };
                QObject::connect(socket, &QLocalSocket::readyRead, socket, read);
                QObject::connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                read();
            }
        });
        if (command == "--warm") {
            backend.warmSpeech();
            backend.refreshShortcuts();
        } else if (command != "--voice")
            backend.start();
    }
    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
            window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (qstrcmp(shortcut->metaObject()->className(), "QQuickShortcut") == 0 &&
                        shortcut->property("enabled").toBool() &&
                        QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS")
                              ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS")
                              : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
