// Host test for the daily play time (main/apps/play_time.cc).
#include <climits>
#include <cstdio>
#include <set>

#include "play_time.h"

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

void TestNoLimit() {
    apps::PlayTime time;
    Check(!time.limited(), "no limit at first");
    Check(time.LeftSeconds() == INT_MAX, "no limit leaves all the time");
    for (int i = 0; i < 4000; ++i)
        time.AddPlayed(1000);
    Check(!time.TimeUp(), "never up without a limit");
    Check(time.used_seconds() == 4000, "still counted without a limit");
}

void TestLimit() {
    apps::PlayTime time;
    time.SetLimit(15);
    Check(time.LeftSeconds() == 15 * 60, "full time left");
    int saves = 0;
    for (int i = 0; i < 15 * 60 - 1; ++i)
        saves += time.AddPlayed(1000);
    Check(saves == 14, "saved once a minute");
    Check(time.LeftSeconds() == 1, "one second left");
    Check(!time.TimeUp(), "not up yet");
    Check(!time.AddPlayed(500), "no save within a minute");
    Check(time.LeftSeconds() == 1, "half a second rounds up");
    Check(time.AddPlayed(500), "saved when the time runs out");
    Check(time.TimeUp(), "up at the limit");
    Check(time.LeftSeconds() == 0, "nothing left");
    Check(!time.AddPlayed(400), "no save just for more time once up");

    // Out of time before a whole minute: saved then too.
    apps::PlayTime other;
    other.Load(15, 0, 0);
    other.SetLimit(15);
    for (int i = 0; i < 14 * 60 + 30; ++i)
        other.AddPlayed(1000);
    other.SetLimit(14);
    Check(other.TimeUp(), "a lower limit ends it");
}

void TestSteps() {
    apps::PlayTime time;
    time.SetLimit(15);
    time.AddPlayed(600000);
    Check(time.used_seconds() == 1, "a stall counts as at most one second");
    time.AddPlayed(-5);
    time.AddPlayed(0);
    Check(time.used_seconds() == 1, "no time back");
}

void TestDays() {
    apps::PlayTime time;
    time.SetLimit(30);
    for (int i = 0; i < 600; ++i)
        time.AddPlayed(1000);
    Check(!time.SetToday(0), "an unknown day changes nothing");
    Check(time.used_seconds() == 600, "kept while the day is unknown");
    Check(time.SetToday(100), "the day becomes known");
    Check(time.used_seconds() == 600, "time from before the clock counts for today");
    Check(!time.SetToday(100), "same day");
    Check(time.SetToday(101), "next day");
    Check(time.used_seconds() == 0, "a new day starts from nothing");
    Check(time.day() == 101, "day kept");
}

void TestLoadAndExtra() {
    apps::PlayTime time;
    time.Load(30, 30 * 60 + 5, 200);
    Check(time.TimeUp(), "loaded as up");
    time.AddExtra();
    Check(time.LeftSeconds() == 15 * 60 - 5, "fifteen more minutes");
    time.AddExtra();
    time.AddExtra();
    Check(time.used_seconds() == 0, "extra never below nothing");
    time.Load(-3, -9, -1);
    Check(time.limit_minutes() == 0 && time.used_seconds() == 0 && time.day() == 0,
          "bad values load as nothing");
}

void TestPuzzle() {
    std::set<int> answers;
    for (uint32_t r = 0; r < 1000; ++r) {
        const apps::Puzzle p = apps::MakePuzzle(r * 2654435761u);
        Check(p.a >= 3 && p.a <= 9, "first number 3-9");
        Check(p.b >= 12 && p.b <= 19, "second number 12-19");
        answers.insert(p.answer());
    }
    Check(answers.size() > 30, "many different sums");
}

}  // namespace

int main() {
    TestNoLimit();
    TestLimit();
    TestSteps();
    TestDays();
    TestLoadAndExtra();
    TestPuzzle();
    if (failures == 0)
        std::printf("OK\n");
    return failures == 0 ? 0 : 1;
}
