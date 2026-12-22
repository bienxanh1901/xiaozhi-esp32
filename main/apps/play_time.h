#pragma once

#include <cstdint>

// The play time parents allow each day, and the sum that keeps a child out of
// the Settings. Plain C++ with no LVGL or ESP-IDF, so the host tests can check
// it (scripts/tests/play_time_test.cc).
namespace apps {

class PlayTime {
public:
    // The limits offered in the Settings, in minutes; 0 is no limit.
    static constexpr int kChoices[] = {0, 15, 30, 45, 60};
    static constexpr int kChoiceCount = sizeof(kChoices) / sizeof(kChoices[0]);
    // A parent can give this much more on a day.
    static constexpr int kExtraMinutes = 15;
    // Played time is counted in steps no longer than this, so a stall (the
    // screen locked, a slow task) is not counted as play.
    static constexpr int64_t kMaxStepMs = 1000;

    // As saved: the limit, the seconds played and the day they were played on
    // (0 when the clock was not known).
    void Load(int limit_minutes, int used_seconds, int day);
    int limit_minutes() const { return limit_minutes_; }
    int used_seconds() const { return static_cast<int>(used_ms_ / 1000); }
    int day() const { return day_; }

    void SetLimit(int minutes);
    bool limited() const { return limit_minutes_ > 0; }

    // Today's day number, or 0 while the clock is not known. A new day starts
    // from nothing; time played before the clock was known counts for today.
    // Returns true when that changed what is saved.
    bool SetToday(int today);

    // `ms` more were played. Returns true when it is time to save: a whole
    // minute was passed, or the time ran out.
    bool AddPlayed(int64_t ms);

    // Seconds still left today; a large number when there is no limit.
    int LeftSeconds() const;
    bool TimeUp() const { return limited() && LeftSeconds() == 0; }

    // kExtraMinutes more today (taken off what was played).
    void AddExtra();

private:
    int limit_minutes_ = 0;
    int64_t used_ms_ = 0;
    int day_ = 0;
};

// A sum for grown-ups: a number from 3 to 9 times one from 12 to 19, which a
// young child cannot work out. `random` picks it.
struct Puzzle {
    int a = 0;
    int b = 0;
    int answer() const { return a * b; }
};
Puzzle MakePuzzle(uint32_t random);

}  // namespace apps
