// Host test for main/apps/english_progress.cc; built and run by test_english_progress.py.
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>

#include "english_progress.h"
#include "english_words.h"

using english::Progress;

#define CHECK(cond)                                                  \
    do {                                                             \
        if (!(cond)) {                                               \
            printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                 \
        }                                                            \
    } while (0)

static void TestHardWords() {
    Progress progress;
    progress.Answered("cat", true);
    CHECK(!progress.IsHard("cat"));
    progress.Answered("cat", false);
    CHECK(progress.IsHard("cat") && !progress.IsHard("dog"));
    progress.Answered("cat", true);
    CHECK(progress.IsHard("cat"));
    progress.Answered("cat", false);  // Wrong again: from the start
    progress.Answered("cat", true);
    CHECK(progress.IsHard("cat"));
    Progress loaded;
    loaded.Load(progress.SaveHard(), "", 0, 0);
    loaded.Answered("cat", true);  // The count is kept too
    CHECK(!loaded.IsHard("cat"));

    for (size_t i = 0; i <= Progress::kMaxHard; ++i)
        progress.Answered(("w" + std::to_string(i)).c_str(), false);
    CHECK(!progress.IsHard("cat") && !progress.IsHard("w0") && progress.IsHard("w1"));
    CHECK(progress.SaveHard().size() == Progress::kMaxHard * 9);
}

static void TestStars() {
    CHECK(Progress::StarsFor(4, 10) == 0 && Progress::StarsFor(5, 10) == 1);
    CHECK(Progress::StarsFor(7, 10) == 1 && Progress::StarsFor(8, 10) == 2);
    CHECK(Progress::StarsFor(9, 10) == 2 && Progress::StarsFor(10, 10) == 3);
    Progress progress;
    CHECK(progress.Stars("a") == 0 && !progress.AddStars("a", 0));
    CHECK(progress.AddStars("a", 2) && !progress.AddStars("a", 1) && progress.Stars("a") == 2);
    CHECK(progress.AddStars("a", 3) && progress.AddStars("b", 1));
    Progress loaded;
    loaded.Load("", progress.SaveStars(), 0, 0);
    CHECK(loaded.Stars("a") == 3 && loaded.Stars("b") == 1);
    loaded.Load("garbage", "zzzzzzzz1000000019", 0, -3);
    CHECK(loaded.SaveHard().empty() && loaded.SaveStars().empty() && loaded.Streak(0) == 0);

    // No two topics share a hash.
    std::set<uint32_t> hashes;
    for (int i = 0; i < english::TopicCount(); ++i)
        CHECK(hashes.insert(Progress::Hash(english::GetTopic(i).name)).second);
}

static void TestStreak() {
    CHECK(Progress::DayNumber(1970, 1, 1) == 0 && Progress::DayNumber(2000, 3, 1) == 11017);
    CHECK(Progress::DayNumber(2028, 3, 1) - Progress::DayNumber(2028, 2, 28) == 2);
    CHECK(Progress::DayNumber(2027, 1, 1) - Progress::DayNumber(2026, 12, 31) == 1);
    Progress progress;
    const int day = Progress::DayNumber(2026, 12, 30);
    CHECK(progress.Streak(day) == 0);
    progress.StudiedOn(day);
    progress.StudiedOn(day);
    CHECK(progress.Streak(day) == 1);
    progress.StudiedOn(day + 1);
    progress.StudiedOn(day + 2);
    CHECK(progress.Streak(day + 2) == 3);
    CHECK(progress.Streak(day + 3) == 3);  // Not studied yet today
    CHECK(progress.Streak(day + 4) == 0);  // A day missed
    CHECK(progress.Streak(0) == 3);        // The date is not known
    progress.StudiedOn(day + 4);
    CHECK(progress.Streak(day + 4) == 1);
    progress.StudiedOn(day);  // The clock went back
    CHECK(progress.Streak(day) == 1 && progress.last_day() == day);
}

int main() {
    TestHardWords();
    TestStars();
    TestStreak();
    return 0;
}
