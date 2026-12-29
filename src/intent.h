#pragma once
#include "actions.h"

// Counts and timing come from the current utterance only. Model output,
// desktop pixels and past conversation cannot start a batch of inputs.
struct SpokenRequest {
    QString command;
    int count = 1, intervalMs = 0;
    bool scheduled = false, invalid = false, again = false;
    static SpokenRequest parse(const QString &text);
    bool needsIntent() const;
    Action direct() const;
};

QStringList intentNames();
Action intentAction(const QString &name);
bool canRepeat(const Action &action);
bool nonCommand(const QString &text);
