#pragma once
#include "actions.h"

// Counts and timing come from the current utterance only. Model output,
// desktop pixels and past conversation cannot start a batch of inputs.
struct SpokenRequest {
    QString command;
    int count = 1, intervalMs = 0;
    bool scheduled = false, invalid = false, again = false;
    enum Adjustment { None, Further, Reverse, Up, Down };
    Adjustment adjustment = None;
    bool small = false;
    static SpokenRequest parse(const QString &text);
    Action followUp(Action last) const;
    bool mayAdjust() const;
    bool needsIntent() const;
    Action direct() const;
};

QStringList intentNames();
QString navigationLabel(const Action &action);
Action intentAction(const QString &name);
bool canRepeat(const Action &action);
bool nonCommand(const QString &text);
