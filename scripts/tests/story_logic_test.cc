// Host test for main/apps/story_logic.cc; built and run by test_story_logic.py.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "story_logic.h"

using namespace stories;

#define CHECK(cond)                                                  \
    do {                                                             \
        if (!(cond)) {                                               \
            printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #cond); \
            exit(1);                                                 \
        }                                                            \
    } while (0)

static void TestShelves() {
    const std::vector<std::string> titles = {"tam cam",    "su tich trau cau", "cay khe",
                                             "ba chu heo", "su tich x",        "3 anh em",
                                             "cinderella"};
    const auto shelves = BuildShelves(titles, 2, 6);
    CHECK(shelves.size() == 7);
    CHECK(shelves[0].kind == Shelf::Kind::kFamous &&
          shelves[0].stories == std::vector<int>({0, 1}));
    CHECK(shelves[1].kind == Shelf::Kind::kLegends &&
          shelves[1].stories == std::vector<int>({1, 4}));
    CHECK(shelves[2].kind == Shelf::Kind::kEnglish && shelves[2].stories == std::vector<int>({6}));
    CHECK(shelves[3].letter == '#' && shelves[4].letter == 'B' && shelves[5].letter == 'C' &&
          shelves[6].letter == 'T');
    CHECK(shelves[5].stories == std::vector<int>({2}));  // Not the English one
    CHECK(BuildShelves({}, 20, 0).empty());
}

static void TestFavorites() {
    Favorites favorites;
    const uint32_t a = Favorites::Hash("tam_cam.opus"), b = Favorites::Hash("so_dua.opus");
    CHECK(a != b);
    CHECK(favorites.Toggle(a) && favorites.Toggle(b));
    Favorites loaded;
    loaded.Load(favorites.Save());
    CHECK(loaded.Contains(a) && loaded.Contains(b));
    CHECK(loaded.Toggle(a) && !loaded.Contains(a) && loaded.Contains(b));
    loaded.Load("zzzzzzzz1234");  // Damaged: ignored
    CHECK(loaded.Save().empty());
    for (uint32_t i = 0; i < Favorites::kMax; ++i)
        CHECK(loaded.Toggle(i));
    CHECK(!loaded.Toggle(1000) && !loaded.Contains(1000));
    CHECK(loaded.Toggle(3) && loaded.Toggle(1000));
}

using Action = Teller::Action;
using Phase = Teller::Phase;
using Error = Teller::Error;

static Teller::Input Waiting(int64_t now, bool online, bool idle) {
    return {now, online, idle, false, End::kNone};
}
static Teller::Input Playing(int64_t now) { return {now, true, false, true, End::kNone}; }
static Teller::Input Ended(int64_t now, End end) { return {now, true, true, false, end}; }

static void TestOneStory() {
    Teller teller;
    CHECK(teller.Current() == -1 && !teller.Active());
    teller.Skip(1, 0);
    CHECK(!teller.Active());
    teller.Start({5, 6, 7}, 1, 1000);
    CHECK(teller.Current() == 6 && teller.phase() == Phase::kWaiting && !teller.Telling());
    CHECK(teller.Step(Waiting(1100, false, true)) == Action::kNone);
    CHECK(teller.Step(Waiting(1200, true, false)) == Action::kNone);
    CHECK(teller.Step(Waiting(1300, true, true)) == Action::kPlay);
    CHECK(teller.Step(Waiting(1400, true, true)) == Action::kNone);  // Asked once
    CHECK(teller.Step(Playing(1500)) == Action::kNone);
    CHECK(teller.phase() == Phase::kPlaying && teller.Telling());
    // Drained, but the end is not reported yet.
    CHECK(teller.Step({9000, true, false, false, End::kNone}) == Action::kNone);
    CHECK(teller.Active());
    CHECK(teller.Step(Ended(9100, End::kCompleted)) == Action::kNone);
    CHECK(!teller.Active() && teller.error() == Error::kNone && teller.Current() == 6);
    teller.Skip(-2, 10000);
    CHECK(teller.Current() == 7 && teller.Active());
    teller.Skip(1, 10000);
    CHECK(teller.Current() == 5);
}

static void TestErrors() {
    Teller teller;
    teller.Start({1}, 0, 0);
    CHECK(teller.Step(Waiting(Teller::kWaitMs, false, true)) == Action::kNone);
    CHECK(!teller.Active() && teller.error() == Error::kNoNetwork);
    teller.Start({1}, 0, 0);
    CHECK(teller.error() == Error::kNone);
    CHECK(teller.Step(Waiting(1, true, true)) == Action::kPlay);
    CHECK(teller.Step(Ended(2, End::kFailed)) == Action::kNone);
    CHECK(!teller.Active() && teller.error() == Error::kFailed);
    teller.Start({1}, 0, 0);
    CHECK(teller.Step(Waiting(1, true, true)) == Action::kPlay);
    CHECK(teller.Step(Waiting(1 + Teller::kOpenMs, true, true)) == Action::kStop);
    CHECK(teller.error() == Error::kFailed);
}

static void TestTimer() {
    constexpr int64_t kMinute = 60 * 1000;
    Teller teller;
    teller.SetMinutes(15, 0);
    teller.Start({1, 2}, 0, 0);
    CHECK(teller.RemainingMs(0) == 0);  // Counted from the first sound
    CHECK(teller.Step(Waiting(1000, true, true)) == Action::kPlay);
    teller.Step(Playing(2000));
    CHECK(teller.RemainingMs(2000) == 15 * kMinute);
    // One story after another, still telling in between.
    teller.Step(Ended(5 * kMinute, End::kCompleted));
    CHECK(teller.Current() == 2 && teller.phase() == Phase::kWaiting && teller.Telling());
    CHECK(teller.Step(Waiting(5 * kMinute, true, true)) == Action::kPlay);
    teller.Step(Playing(5 * kMinute + 500));
    CHECK(teller.RemainingMs(5 * kMinute) == 10 * kMinute + 2000);  // Not restarted
    CHECK(teller.Step(Playing(15 * kMinute + 2000)) == Action::kStop);
    CHECK(!teller.Active() && teller.minutes() == 15);

    // Stopped by someone: it does not go on.
    teller.Start({1, 2}, 0, 0);
    teller.Step(Waiting(1, true, true));
    teller.Step(Playing(2));
    teller.Step(Ended(3, End::kStopped));
    CHECK(!teller.Active() && teller.Current() == 1);

    // Set, changed and turned off while playing.
    teller.SetMinutes(0, 0);
    teller.Start({1, 2}, 0, 0);
    teller.Step(Waiting(1, true, true));
    teller.Step(Playing(2));
    CHECK(teller.RemainingMs(2) == 0);
    teller.SetMinutes(30, 10);
    CHECK(teller.RemainingMs(10) == 30 * kMinute);
    teller.SetMinutes(0, 20);
    teller.Step(Ended(30, End::kCompleted));
    CHECK(!teller.Active());
}

int main() {
    TestShelves();
    TestFavorites();
    TestOneStory();
    TestErrors();
    TestTimer();
    return 0;
}
