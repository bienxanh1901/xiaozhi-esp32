#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// What a child has learned in the English app: the words to ask again, the
// stars of each topic and the days in a row. Plain C++ with no LVGL or ESP-IDF,
// so the host tests can check it (scripts/tests/english_progress_test.cc).
namespace english {

class Progress {
public:
    static constexpr size_t kMaxHard = 80;  // Hard words kept; the oldest go first
    static constexpr int kRightToClear = 2;
    static constexpr int kMaxStars = 3;

    // Words and topics are kept as hashes of their text: short enough for NVS,
    // and still right when the lists change order.
    static uint32_t Hash(const char* text);

    // The answer to one question. A wrong first try makes the word hard until
    // it is right at the first try kRightToClear times.
    void Answered(const char* word, bool first_try);
    bool IsHard(const char* word) const;

    // Stars for a round: 1 from half right, 2 from 80%, 3 for all.
    static int StarsFor(int score, int questions);
    // The topic keeps its best. Returns true when it got better.
    bool AddStars(const char* topic, int stars);
    int Stars(const char* topic) const;

    // Days are numbered (DayNumber()). A round was finished on this day.
    static int DayNumber(int year, int month, int day);
    void StudiedOn(int day);
    // Days in a row up to `today`, or as last known when today is not (0).
    // Yesterday's row still stands: there is time to go on with it.
    int Streak(int today) const;

    std::string SaveHard() const;
    std::string SaveStars() const;
    int last_day() const { return last_day_; }
    int streak() const { return streak_; }
    void Load(const std::string& hard, const std::string& stars, int last_day, int streak);

private:
    struct Entry {
        uint32_t hash;
        int value;  // Hard words: right answers still needed; topics: stars
    };
    std::vector<Entry> hard_;
    std::vector<Entry> stars_;
    int last_day_ = 0;
    int streak_ = 0;

    static std::string Save(const std::vector<Entry>& entries);
    static std::vector<Entry> Parse(const std::string& text, int max_value);
};

}  // namespace english
