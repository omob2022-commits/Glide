// Opt-in. Only --online or --astra sends fixed prompts and ALSA sample transcripts.
#include "listener.h"
#include "planner.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QDebug>
#include <QStandardPaths>
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    if (!QStandardPaths::findExecutable("pw-record").endsWith("/tests/audio/pw-record"))
        return 2;
    Listener mic;
    Planner planner;
    QElapsedTimer clock;
    bool online = app.arguments().contains("--online") || app.arguments().contains("--astra");
    if (app.arguments().contains("--astra"))
        planner.setEngine(2);
    int turns = online ? 10 : 1;
    int heard = 0, first = 0, trailing = 0;
    QStringList samples{"Front_Center", "Rear_Left", "Front_Right", "Front_Left", "Rear_Right"};
    auto start = [&] {
        qputenv("SAMPLE", samples[turns % samples.size()].toUtf8());
        clock.start();
        mic.start();
    };
    QObject::connect(&mic, &Listener::onset, &app, [&] { qInfo() << "onset" << clock.elapsed(); });
    QObject::connect(&mic, &Listener::trailing, &app, [&] { trailing = clock.elapsed(); });
    QObject::connect(&mic, &Listener::partial, &app,
                     [&](QString text) { qInfo() << "partial" << clock.elapsed() << text; });
    QObject::connect(&mic, &Listener::completed, &app, [&](QString text, int quiet, int decode) {
        // Inference now overlaps the pause. The trailing signal fires at
        // six quiet 32 ms blocks, so counting all decode time twice is wrong.
        heard = clock.elapsed() - trailing + 6 * 32;
        mic.stop();
        qInfo() << "heard" << text << "silence" << quiet << "decode" << decode;
        if (text.isEmpty() || !online) {
            app.exit(text.isEmpty());
            return;
        }
        clock.restart();
        first = 0;
        QJsonObject task{{"goal", "Name the opposite speaker position to " + text}, {"guide", true}};
        planner.ask(QString::fromUtf8(QJsonDocument(task).toJson(QJsonDocument::Compact)), {}, true);
    });
    auto fail = [&](QString message) {
        qWarning() << message;
        app.exit(1);
    };
    QObject::connect(&mic, &Listener::failed, &app, fail);
    QObject::connect(&planner, &Planner::failed, &app, fail);
    QObject::connect(&planner, &Planner::limitsChanged, &app, [&] {
        qInfo() << "used" << planner.used;
        if (!planner.available || planner.used >= 98)
            app.exit(4);
        else
            start();
    });
    QObject::connect(&planner, &Planner::stream, &app, [&](QString text) {
        if (!first && text.trimmed().size() >= 4)
            first = clock.elapsed();
    });
    QObject::connect(&planner, &Planner::result, &app, [&](QJsonObject obj) {
        qInfo() << "first" << first << "complete" << clock.elapsed() << "total"
                << heard + (first ? first : clock.elapsed()) << obj["message"].toString();
        if (--turns)
            start();
        else
            app.exit(0);
    });
    QTimer::singleShot(0, &app, [&] {
        if (online)
            planner.refresh();
        else
            start();
    });
    QTimer::singleShot(online ? 150000 : 6000, &app, [&] { app.exit(3); });
    return app.exec();
}
