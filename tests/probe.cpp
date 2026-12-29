// Opt-in live integration benchmark. Only sends a generated test image.
#include "planner.h"
#include <QGuiApplication>
#include <QPainter>
#include <QBuffer>
#include <QElapsedTimer>
#include <QDebug>
int main(int argc, char **argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    Planner server;
    QImage image(1024, 576, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.fillRect(650, 210, 180, 70, Qt::blue);
    painter.setPen(Qt::white);
    painter.drawText(QRect(650, 210, 180, 70), Qt::AlignCenter, "Continue");
    painter.end();
    QByteArray jpg;
    QBuffer out(&jpg);
    out.open(QIODevice::WriteOnly);
    image.save(&out, "JPEG", 87);
    QElapsedTimer clock;
    QObject::connect(&server, &Planner::limitsChanged, &app, [&] {
        if (!server.available || server.used > 85) {
            app.exit(2);
            return;
        }
        qInfo() << "Usage" << server.used << "%";
        clock.start();
        server.ask(R"({"goal":"Point at the Continue button","width":1024,"height":576,"guide":false})", jpg, true);
    });
    QObject::connect(&server, &Planner::stream, &app,
                     [&](QString text) { qInfo() << clock.elapsed() << "stream" << text; });
    QObject::connect(&server, &Planner::usage, &app,
                     [](int i, int c, int o) { qInfo() << "Tokens in/cached/out" << i << c << o; });
    QObject::connect(&server, &Planner::failed, &app, [&](QString error) {
        qWarning() << error;
        app.exit(1);
    });
    QObject::connect(&server, &Planner::result, &app, [&](QJsonObject answer) {
        qInfo() << clock.elapsed() << "ms" << answer;
        app.exit(answer["action"] == "point" &&
                         QRect(650, 210, 180, 70).contains(answer["x"].toInt(), answer["y"].toInt())
                     ? 0
                     : 1);
    });
    server.refresh();
    return app.exec();
}
