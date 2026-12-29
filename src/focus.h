#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QRect>

// An app window and its underlying monitor are separate consent scopes.
struct Focus {
    enum Kind { Unavailable, Locked, Desktop, Window };
    Kind kind = Unavailable;
    QString id, name, title;
    QRect bounds;
    int pid = 0;
    QRect monitor;

    static Focus resolve(const QJsonObject &window, const QJsonArray &monitors);
};
