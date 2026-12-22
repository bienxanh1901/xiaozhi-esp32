#include "english_progress.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace english {

namespace {

template <typename Entries>
auto Find(Entries& entries, uint32_t hash) {
    return std::find_if(entries.begin(), entries.end(),
                        [hash](const auto& entry) { return entry.hash == hash; });
}

}  // namespace

uint32_t Progress::Hash(const char* text) {
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const char* c = text; *c != '\0'; ++c)
        hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619u;
    return hash;
}

void Progress::Answered(const char* word, bool first_try) {
    const uint32_t hash = Hash(word);
    auto it = Find(hard_, hash);
    if (first_try) {
        if (it != hard_.end() && --it->value <= 0)
            hard_.erase(it);
        return;
    }
    // Wrong again: back to the end, as the newest.
    if (it != hard_.end())
        hard_.erase(it);
    else if (hard_.size() >= kMaxHard)
        hard_.erase(hard_.begin());
    hard_.push_back({hash, kRightToClear});
}

bool Progress::IsHard(const char* word) const { return Find(hard_, Hash(word)) != hard_.end(); }

int Progress::StarsFor(int score, int questions) {
    if (questions <= 0 || score * 2 < questions)
        return 0;
    if (score >= questions)
        return 3;
    return score * 10 >= questions * 8 ? 2 : 1;
}

bool Progress::AddStars(const char* topic, int stars) {
    if (stars <= Stars(topic))
        return false;
    const uint32_t hash = Hash(topic);
    auto it = Find(stars_, hash);
    if (it != stars_.end())
        it->value = stars;
    else
        stars_.push_back({hash, stars});
    return true;
}

int Progress::Stars(const char* topic) const {
    auto it = Find(stars_, Hash(topic));
    return it != stars_.end() ? it->value : 0;
}

int Progress::DayNumber(int year, int month, int day) {
    // Days since 1970-01-01, counting years from March so that the leap day
    // comes last.
    if (month <= 2) {
        --year;
        month += 12;
    }
    return 365 * year + year / 4 - year / 100 + year / 400 + (153 * (month - 3) + 2) / 5 + day - 1 -
           719468;
}

void Progress::StudiedOn(int day) {
    if (day == last_day_ && streak_ > 0)
        return;
    // A day before the last one means the clock was wrong: go on from here.
    if (day > last_day_)
        streak_ = day == last_day_ + 1 ? streak_ + 1 : 1;
    last_day_ = day;
    streak_ = std::max(streak_, 1);
}

int Progress::Streak(int today) const { return today > 0 && today > last_day_ + 1 ? 0 : streak_; }

// Nine characters each: the hash in hex and the value.
std::string Progress::Save(const std::vector<Entry>& entries) {
    std::string text;
    for (const Entry& entry : entries) {
        char part[16];
        snprintf(part, sizeof(part), "%08lx%d", static_cast<unsigned long>(entry.hash),
                 entry.value % 10);
        text += part;
    }
    return text;
}

std::vector<Progress::Entry> Progress::Parse(const std::string& text, int max_value) {
    std::vector<Entry> entries;
    for (size_t i = 0; i + 9 <= text.size(); i += 9) {
        const std::string hex = text.substr(i, 8);
        char* end = nullptr;
        const uint32_t hash = static_cast<uint32_t>(strtoul(hex.c_str(), &end, 16));
        const int value = text[i + 8] - '0';
        if (*end == '\0' && value >= 1 && value <= max_value &&
            Find(entries, hash) == entries.end())
            entries.push_back({hash, value});
    }
    return entries;
}

std::string Progress::SaveHard() const { return Save(hard_); }
std::string Progress::SaveStars() const { return Save(stars_); }

void Progress::Load(const std::string& hard, const std::string& stars, int last_day, int streak) {
    hard_ = Parse(hard, kRightToClear);
    if (hard_.size() > kMaxHard)
        hard_.resize(kMaxHard);
    stars_ = Parse(stars, kMaxStars);
    last_day_ = last_day;
    streak_ = std::max(streak, 0);
}

}  // namespace english
