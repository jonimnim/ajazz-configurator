#pragma once

#include <QColor>
#include <QDateTime>
#include <QPair>

struct LightingSchedule {
    bool enabled = false;
    QTime dayStart{8, 0};
    QTime nightStart{22, 0};
    QColor dayColor{"#F5F5FF"};
    QColor nightColor{"#FF8C40"};

    bool operator!=(const LightingSchedule& other) const {
        return enabled != other.enabled || dayStart != other.dayStart || nightStart != other.nightStart
            || dayColor != other.dayColor || nightColor != other.nightColor;
    }

    // The date belongs to the start of the period, even when it crosses midnight.
    using Period = QPair<QDate, bool>;
    Period periodAt(const QDateTime& now) const {
        const auto time = now.time();
        const bool day = dayStart < nightStart ? time >= dayStart && time < nightStart
                                               : time >= dayStart || time < nightStart;
        const auto start = day ? dayStart : nightStart;
        return {now.date().addDays(time < start ? -1 : 0), day};
    }

    QColor colorAt(const QDateTime& now) const {
        const bool fromDay = periodAt(now).second;
        const auto start = fromDay ? dayStart : nightStart;
        const auto end = fromDay ? nightStart : dayStart;
        const auto& from = fromDay ? dayColor : nightColor;
        const auto& to = fromDay ? nightColor : dayColor;
        constexpr int DayMs = 24 * 60 * 60 * 1000;
        const int duration = (start.msecsTo(end) + DayMs) % DayMs;
        if (duration == 0)
            return from;
        const int elapsed = (start.msecsTo(now.time()) + DayMs) % DayMs;
        const double progress = double(elapsed) / duration;
        const auto mix = [progress](int from, int to) { return qRound(from + (to - from) * progress); };
        return QColor(mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue()));
    }
};
