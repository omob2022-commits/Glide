// Opt-in. Generated images and fixed test questions only, no input injection.
#include "planner.h"
#include <QBuffer>
#include <QDebug>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonArray>
#include <QPainter>
int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_FORCE_STDERR_LOGGING", "1");
    QGuiApplication app(argc, argv);
    const bool chat = app.arguments().contains("--chat");
    const bool adjustments = app.arguments().contains("--adjustments");
    const bool intents = adjustments || app.arguments().contains("--intents");
    QList<QPair<QString, QString>> samples{
        {"Can we lose the tab I'm on now?", "close_tab"},
        {"Would you get this whole browser window out of here by closing it?", "close_window"},
        {"A little farther down the page would be great.", "small_scroll_down"},
        {"Where can I find out how to close the window?", "screen"}};
    if (adjustments)
        samples = {{"We overshot it, back up a touch.", "small_reverse"},
                   {"A tiny bit further in that direction please.", "small_same"},
                   {"Go back the opposite direction twice.", "reverse"},
                   {"We went too far. Where is the search button?", "screen"}};
    Planner planner;
    planner.setEngine(app.arguments().contains("--sol-fast")     ? Planner::SolFast
                      : app.arguments().contains("--astra-fast") ? Planner::AstraFast
                      : app.arguments().contains("--astra")      ? Planner::Astra
                                                                 : Planner::TerraFast);
    int i = 0, first = 0, errors = 0;
    QElapsedTimer clock;
    QRect button;
    auto ask = [&] {
        if (intents) {
            clock.start();
            planner.interpret(samples[i].first, "google-chrome", adjustments ? "scroll_down" : "");
            return;
        }
        button = QRect(110 + (i * 137) % 660, 80 + (i * 89) % 330, 180, 70);
        QByteArray jpg;
        if (!chat) {
            QImage image(1024, 576, QImage::Format_RGB32);
            image.fill(Qt::white);
            QPainter p(&image);
            p.fillRect(button, Qt::blue);
            p.setPen(Qt::white);
            p.drawText(button, Qt::AlignCenter, "Continue");
            p.end();
            QBuffer out(&jpg);
            out.open(QIODevice::WriteOnly);
            image.save(&out, "JPEG", 87);
        }
        QString goal = chat ? QString("How much is %1 plus 2? Answer in words.").arg(i + 10)
                            : "Point to the center of the Continue button.";
        QJsonObject task{{"goal", goal},
                         {"guide", false},
                         {"width", 1024},
                         {"height", 576},
                         {"app", "Test"},
                         {"previous", QJsonArray{}},
                         {"conversation", QJsonArray{}},
                         {"following", false}};
        first = 0;
        clock.start();
        planner.ask(QString::fromUtf8(QJsonDocument(task).toJson(QJsonDocument::Compact)), jpg, true);
    };
    QObject::connect(&planner, &Planner::limitsChanged, &app, [&] {
        qInfo() << "limit" << planner.used << planner.weekly;
        if (!planner.available || planner.used >= 93 || planner.weekly >= 98) {
            app.exit(2);
            return;
        }
        ask();
    });
    QObject::connect(&planner, &Planner::failed, &app, [&](QString msg) {
        qWarning() << msg;
        app.exit(1);
    });
    QObject::connect(&planner, &Planner::stream, &app, [&](QString s) {
        if (!first && s.trimmed().size() >= 4)
            first = clock.elapsed();
    });
    QObject::connect(&planner, &Planner::usage, &app,
                     [](int in, int cached, int out) { qInfo() << "tokens" << in << cached << out; });
    QObject::connect(&planner, &Planner::result, &app, [&](QJsonObject o) {
        int total = clock.elapsed();
        if (intents) {
            auto result = o["intent"].toString();
            qInfo() << samples[i].first << result << total << "ms";
            errors += result != samples[i].second;
            if (++i == samples.size())
                app.exit(errors ? 3 : 0);
            else
                QTimer::singleShot(20, &app, ask);
            return;
        }
        bool ok = chat ? !o["message"].toString().trimmed().isEmpty()
                       : o["action"] == "point" && button.contains(o["x"].toInt(-1), o["y"].toInt(-1));
        qInfo() << "turn" << ++i << "first" << (first ? first : total) << "complete" << total << "ok" << ok
                << o["message"].toString().left(60);
        errors += !ok;
        if (i >= (app.arguments().contains("--ten") ? 10 : 4))
            app.exit(errors ? 3 : 0);
        else
            QTimer::singleShot(20, &app, ask);
    });
    QTimer::singleShot(0, &app, [&] { planner.refresh(); });
    return app.exec();
}
