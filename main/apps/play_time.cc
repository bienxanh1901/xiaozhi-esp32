#include "play_time.h"

#include <algorithm>
#include <climits>

namespace apps {

void PlayTime::Load(int limit_minutes, int used_seconds, int day) {
    limit_minutes_ = std::max(limit_minutes, 0);
    used_ms_ = static_cast<int64_t>(std::max(used_seconds, 0)) * 1000;
    day_ = std::max(day, 0);
}

void PlayTime::SetLimit(int minutes) { limit_minutes_ = std::max(minutes, 0); }

bool PlayTime::SetToday(int today) {
    if (today <= 0 || today == day_)
        return false;
    if (day_ != 0)
        used_ms_ = 0;  // A new day
    day_ = today;
    return true;
}

bool PlayTime::AddPlayed(int64_t ms) {
    if (ms <= 0)
        return false;
    const bool was_up = TimeUp();
    const int64_t before = used_ms_;
    used_ms_ += std::min(ms, kMaxStepMs);
    return before / 60000 != used_ms_ / 60000 || (!was_up && TimeUp());
}

int PlayTime::LeftSeconds() const {
    if (!limited())
        return INT_MAX;
    const int64_t left_ms = static_cast<int64_t>(limit_minutes_) * 60000 - used_ms_;
    return left_ms <= 0 ? 0 : static_cast<int>((left_ms + 999) / 1000);
}

void PlayTime::AddExtra() {
    used_ms_ = std::max<int64_t>(used_ms_ - static_cast<int64_t>(kExtraMinutes) * 60000, 0);
}

Puzzle MakePuzzle(uint32_t random) {
    Puzzle puzzle;
    puzzle.a = 3 + static_cast<int>(random % 7);
    puzzle.b = 12 + static_cast<int>((random / 7) % 8);
    return puzzle;
}

}  // namespace apps
