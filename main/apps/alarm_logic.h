#pragma once

#include <ctime>
#include <string>

// The daily alarm of the Clock app. Plain C++ with no LVGL or ESP-IDF, so the
// host tests can check it (scripts/tests/alarm_logic_test.cc).
namespace apps {

struct Alarm {
    bool on = false;
    int hour = 6;
    int minute = 30;
    bool weekdays_only = false;  // Monday to Friday

    // Minutes after midnight, kept in range.
    int MinuteOfDay() const;
    // Steps the hour, or the minute by `step`, wrapping around the clock.
    void AddHours(int hours);
    void AddMinutes(int minutes);

    // Whether it rings on this day of the week (0 is Sunday, as in std::tm).
    bool RingsOn(int weekday) const;
    // Whether `now` is the minute it rings.
    bool Due(const std::tm& now) const;
    // Whole minutes from `now` to the next time it rings, never 0 (in its own
    // minute that is the next day's); -1 when it is off.
    int MinutesUntil(const std::tm& now) const;
};

// "Reo sau 8 giờ 15 phút", "Reo sau 5 phút"; "Rings in 8 h 15 min".
std::string RingsIn(int minutes, bool english = false);

}  // namespace apps
