#pragma once
#include "model.h"
inline Obj statistics(QList<qint64> times, double hz) {
    check(times.size() >= 3 && hz > 0, "Too few presentation samples. Keep the output visible.");
    QList<double> intervals, errors;
    int missed = 0;
    for (int i = 1; i < times.size(); i++) {
        double dt = (times[i] - times[i - 1]) / 1e6;
        check(dt > 0, "Non-increasing presentation timestamps.");
        intervals << dt;
        errors << qAbs(dt - 1000 / hz);
        missed += qMax(0, qRound(dt * hz / 1000) - 1);
    }
    QJsonArray raw;
    for (double dt : intervals)
        raw.append(dt);
    std::sort(intervals.begin(), intervals.end());
    std::sort(errors.begin(), errors.end());
    auto n = intervals.size();
    return {{"configuredHz", hz},
            {"presentedHz", n * 1e9 / (times.last() - times.first())},
            {"medianMs", (intervals[(n - 1) / 2] + intervals[n / 2]) / 2},
            {"p95DeviationMs", errors[qCeil(n * .95) - 1]},
            {"p99DeviationMs", errors[qCeil(n * .99) - 1]},
            {"estimatedMissedIntervals", missed},
            {"intervalsMs", raw}};
}
Obj probe(QString name, double hz);
