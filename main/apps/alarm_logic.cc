#include "alarm_logic.h"

#include <cstdio>

namespace apps {

namespace {

constexpr int kDay = 24 * 60;

int Wrap(int value, int range) { return ((value % range) + range) % range; }

}  // namespace

int Alarm::MinuteOfDay() const { return Wrap(hour, 24) * 60 + Wrap(minute, 60); }

void Alarm::AddHours(int hours) { hour = Wrap(hour + hours, 24); }

void Alarm::AddMinutes(int minutes) { minute = Wrap(minute + minutes, 60); }

bool Alarm::RingsOn(int weekday) const {
    weekday = Wrap(weekday, 7);
    return !weekdays_only || (weekday >= 1 && weekday <= 5);
}

bool Alarm::Due(const std::tm& now) const {
    return on && RingsOn(now.tm_wday) && now.tm_hour * 60 + now.tm_min == MinuteOfDay();
}

int Alarm::MinutesUntil(const std::tm& now) const {
    if (!on)
        return -1;
    const int now_minute = now.tm_hour * 60 + now.tm_min;
    for (int day = 0; day <= 7; ++day) {
        const int minutes = day * kDay + MinuteOfDay() - now_minute;
        if (minutes > 0 && RingsOn(now.tm_wday + day))
            return minutes;
    }
    return -1;  // Not reached: some day of any week rings
}

std::string RingsIn(int minutes, bool english) {
    char text[48];
    if (minutes < 60)
        snprintf(text, sizeof(text), english ? "Rings in %d min" : "Reo sau %d phút", minutes);
    else if (minutes % 60 == 0)
        snprintf(text, sizeof(text), english ? "Rings in %d h" : "Reo sau %d giờ", minutes / 60);
    else
        snprintf(text, sizeof(text), english ? "Rings in %d h %d min" : "Reo sau %d giờ %d phút",
                 minutes / 60, minutes % 60);
    return text;
}

}  // namespace apps
