// Optional integration test for the real compositor. Never approve a capture.
#include "backend.h"
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>
#include <QTimer>

static void scheduleProbe() {
    QTimer::singleShot(650, [] {
        for (auto *w : QGuiApplication::allWindows()) {
            auto *context = QQmlEngine::contextForObject(w);
            if (!context || w->title() != "Glide")
                continue;
            auto *b = qobject_cast<Backend *>(context->contextProperty("backend").value<QObject *>());
            if (!b)
                continue;
            QObject::connect(b, &Backend::changed, b, [b] {
                qInfo() << b->phase << b->status;
                if (b->phase == "share" || (b->phase == "idle" && !b->status.isEmpty())) {
                    const bool success = b->phase == "share";
                    QTimer::singleShot(0, [success] { QCoreApplication::exit(success ? 0 : 1); });
                }
            });
            b->submit("What is on this screen?");
            return;
        }
        qWarning() << "Could not locate Glide";
        QCoreApplication::exit(2);
    });
}
Q_COREAPP_STARTUP_FUNCTION(scheduleProbe)
