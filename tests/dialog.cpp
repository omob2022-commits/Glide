// Opt-in instrumented pass through the actual live UI. Use only a synthetic
// recording supplied by a fixture pw-record, with no screen sharing or controls.
#include "backend.h"
#include "theme.h"
#include "translator.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QDebug>
int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QTemporaryDir dir;
    if (!dir.isValid() || !QStandardPaths::findExecutable("pw-record").endsWith("/build/dialog/pw-record"))
        return 2;
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle("Material");
    Theme theme(dir.path());
    Translator translator(dir.path() + "/language");
    Backend backend;
    backend.setOption("liveMode", 0);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.load(QUrl("qrc:/Main.qml"));
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QElapsedTimer clock;
    QString previous;
    qint64 delta = 0;
    bool rendered = true;
    int replies = 0;
    clock.start();
    // Disconnect both observers before the captured locals go out of scope.
    QObject observer;
    QObject::connect(&backend, &Backend::changed, &observer, [&] {
        QString text = backend.phase + " " + backend.transcript;
        if (text != previous) {
            qInfo() << clock.elapsed() << text;
            previous = text;
            if (backend.phase == "hearing")
                rendered = false;
            if (backend.phase == "idle" && !backend.reply.isEmpty())
                qInfo() << clock.elapsed() << backend.reply;
        }
        if (!rendered && !delta && backend.reply.size() >= 4)
            delta = clock.elapsed();
    });
    QObject::connect(
        window, &QQuickWindow::frameSwapped, &observer,
        [&] {
            if (delta) {
                qInfo() << "first text" << delta << "drawn" << clock.elapsed() << "render ms"
                        << clock.elapsed() - delta;
                rendered = true;
                ++replies;
                delta = 0;
            }
        },
        Qt::QueuedConnection);
    const int warmup = app.arguments().contains("--warm") ? 4500 : 0;
    if (warmup)
        backend.warmSpeech();
    QTimer::singleShot(warmup, &backend, &Backend::toggleLive);
    QTimer::singleShot(30000 + warmup, &app, [&] {
        backend.endLive();
        app.exit(replies >= 3 ? 0 : 1);
    });
    return app.exec();
}
