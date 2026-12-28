// Host test for the Clock app's daily alarm (main/apps/alarm_logic.cc).
#include <cstdio>
#include <string>

#include "alarm_logic.h"

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

std::tm At(int weekday, int hour, int minute) {
    std::tm t = {};
    t.tm_wday = weekday;
    t.tm_hour = hour;
    t.tm_min = minute;
    return t;
}

void TestSteps() {
    apps::Alarm alarm;
    alarm.hour = 23;
    alarm.AddHours(1);
    Check(alarm.hour == 0, "hour wraps up");
    alarm.AddHours(-1);
    Check(alarm.hour == 23, "hour wraps down");
    alarm.minute = 55;
    alarm.AddMinutes(5);
    Check(alarm.minute == 0, "minute wraps up");
    alarm.AddMinutes(-5);
    Check(alarm.minute == 55, "minute wraps down");
    alarm.hour = 30;
    alarm.minute = -10;
    Check(alarm.MinuteOfDay() == 6 * 60 + 50, "bad values kept in range");
}

void TestDue() {
    apps::Alarm alarm;
    alarm.hour = 6;
    alarm.minute = 30;
    Check(!alarm.Due(At(1, 6, 30)), "off never rings");
    alarm.on = true;
    Check(alarm.Due(At(1, 6, 30)), "rings at its minute");
    Check(!alarm.Due(At(1, 6, 31)), "not the minute after");
    Check(alarm.Due(At(0, 6, 30)), "every day rings on Sunday");
    alarm.weekdays_only = true;
    Check(!alarm.Due(At(0, 6, 30)), "weekdays: not Sunday");
    Check(!alarm.Due(At(6, 6, 30)), "weekdays: not Saturday");
    Check(alarm.Due(At(5, 6, 30)), "weekdays: Friday");
}

void TestUntil() {
    apps::Alarm alarm;
    alarm.hour = 6;
    alarm.minute = 30;
    Check(alarm.MinutesUntil(At(1, 6, 0)) == -1, "off: no next time");
    alarm.on = true;
    Check(alarm.MinutesUntil(At(1, 6, 0)) == 30, "later today");
    Check(alarm.MinutesUntil(At(1, 6, 30)) == 24 * 60, "in its minute: tomorrow");
    Check(alarm.MinutesUntil(At(1, 21, 0)) == 9 * 60 + 30, "tomorrow morning");
    alarm.weekdays_only = true;
    // Friday evening: Monday morning.
    Check(alarm.MinutesUntil(At(5, 21, 0)) == 2 * 24 * 60 + 9 * 60 + 30, "over the weekend");
    Check(alarm.MinutesUntil(At(6, 6, 0)) == 2 * 24 * 60 + 30, "Saturday to Monday");
}

void TestText() {
    Check(apps::RingsIn(5) == "Reo sau 5 phút", "minutes");
    Check(apps::RingsIn(120) == "Reo sau 2 giờ", "whole hours");
    Check(apps::RingsIn(9 * 60 + 30) == "Reo sau 9 giờ 30 phút", "hours and minutes");
    Check(apps::RingsIn(5, true) == "Rings in 5 min", "minutes in English");
    Check(apps::RingsIn(120, true) == "Rings in 2 h", "whole hours in English");
    Check(apps::RingsIn(9 * 60 + 30, true) == "Rings in 9 h 30 min", "both in English");
}

}  // namespace

int main() {
    TestSteps();
    TestDue();
    TestUntil();
    TestText();
    if (failures == 0)
        std::printf("OK\n");
    return failures == 0 ? 0 : 1;
}
