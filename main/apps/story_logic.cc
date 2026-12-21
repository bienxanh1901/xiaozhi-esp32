#include "story_logic.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <utility>

namespace stories {

std::vector<Shelf> BuildShelves(const std::vector<std::string>& titles, int famous,
                                int first_english) {
    Shelf best{Shelf::Kind::kFamous, 0, {}};
    Shelf legends{Shelf::Kind::kLegends, 0, {}};
    Shelf english{Shelf::Kind::kEnglish, 0, {}};
    std::map<char, std::vector<int>> letters;
    for (int i = 0; i < static_cast<int>(titles.size()); ++i) {
        const std::string& title = titles[i];
        if (i < famous)
            best.stories.push_back(i);
        if (i >= first_english) {
            english.stories.push_back(i);
        } else if (title.compare(0, 8, "su tich ") == 0) {
            legends.stories.push_back(i);
        } else {
            char letter = title.empty() ? '#' : title[0];
            letter = letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : '#';
            letters[letter].push_back(i);
        }
    }
    std::vector<Shelf> shelves;
    for (Shelf* shelf : {&best, &legends, &english}) {
        if (!shelf->stories.empty())
            shelves.push_back(std::move(*shelf));
    }
    for (auto& [letter, stories] : letters)
        shelves.push_back({Shelf::Kind::kLetter, letter, std::move(stories)});
    return shelves;
}

uint32_t Favorites::Hash(const char* file) {
    uint32_t hash = 2166136261u;  // FNV-1a
    for (const char* c = file; *c != '\0'; ++c)
        hash = (hash ^ static_cast<uint8_t>(*c)) * 16777619u;
    return hash;
}

void Favorites::Load(const std::string& text) {
    hashes_.clear();
    for (size_t i = 0; i + 8 <= text.size() && hashes_.size() < kMax; i += 8) {
        const std::string part = text.substr(i, 8);
        char* end = nullptr;
        const uint32_t hash = static_cast<uint32_t>(strtoul(part.c_str(), &end, 16));
        if (*end == '\0' && !Contains(hash))
            hashes_.push_back(hash);
    }
}

std::string Favorites::Save() const {
    std::string text;
    for (uint32_t hash : hashes_) {
        char part[9];
        snprintf(part, sizeof(part), "%08lx", static_cast<unsigned long>(hash));
        text += part;
    }
    return text;
}

bool Favorites::Contains(uint32_t hash) const {
    return std::find(hashes_.begin(), hashes_.end(), hash) != hashes_.end();
}

bool Favorites::Toggle(uint32_t hash) {
    auto it = std::find(hashes_.begin(), hashes_.end(), hash);
    if (it != hashes_.end()) {
        hashes_.erase(it);
        return true;
    }
    if (hashes_.size() >= kMax)
        return false;
    hashes_.push_back(hash);
    return true;
}

void Teller::Enter(Phase phase, int64_t now_ms) {
    phase_ = phase;
    since_ms_ = now_ms;
}

void Teller::Finish(Error error) {
    phase_ = Phase::kIdle;
    error_ = error;
    deadline_ms_ = 0;
    told_ = false;
}

void Teller::Start(std::vector<int> queue, int position, int64_t now_ms) {
    if (position < 0 || position >= static_cast<int>(queue.size()))
        return;
    queue_ = std::move(queue);
    position_ = position;
    error_ = Error::kNone;
    Enter(Phase::kWaiting, now_ms);
}

void Teller::Skip(int step, int64_t now_ms) {
    if (queue_.empty())
        return;
    const int count = static_cast<int>(queue_.size());
    position_ = ((position_ + step) % count + count) % count;
    error_ = Error::kNone;
    Enter(Phase::kWaiting, now_ms);
}

void Teller::Stop() { Finish(Error::kNone); }

void Teller::SetMinutes(int minutes, int64_t now_ms) {
    minutes_ = minutes;
    deadline_ms_ = minutes > 0 && Telling() ? now_ms + int64_t{minutes} * 60 * 1000 : 0;
}

int64_t Teller::RemainingMs(int64_t now_ms) const {
    return deadline_ms_ > now_ms ? deadline_ms_ - now_ms : 0;
}

int Teller::Current() const { return queue_.empty() ? -1 : queue_[position_]; }

Teller::Action Teller::Step(const Input& in) {
    if (phase_ == Phase::kIdle)
        return Action::kNone;
    if (deadline_ms_ != 0 && in.now_ms >= deadline_ms_) {
        Finish(Error::kNone);
        return Action::kStop;
    }
    if (phase_ == Phase::kWaiting) {
        if (in.online && in.idle) {
            Enter(Phase::kOpening, in.now_ms);
            return Action::kPlay;
        }
        if (in.now_ms - since_ms_ >= kWaitMs)
            Finish(in.online ? Error::kFailed : Error::kNoNetwork);
        return Action::kNone;
    }

    if (in.playing) {
        if (phase_ == Phase::kOpening) {
            Enter(Phase::kPlaying, in.now_ms);
            told_ = true;
            if (minutes_ > 0 && deadline_ms_ == 0)
                deadline_ms_ = in.now_ms + int64_t{minutes_} * 60 * 1000;
        }
        return Action::kNone;
    }
    switch (in.end) {
        case End::kNone:
            // Asked for but not started yet, or its end not reported yet.
            if (in.now_ms - since_ms_ >= kOpenMs && phase_ == Phase::kOpening) {
                Finish(Error::kFailed);
                return Action::kStop;
            }
            break;
        case End::kCompleted:
            if (deadline_ms_ != 0)
                Skip(1, in.now_ms);
            else
                Finish(Error::kNone);
            break;
        case End::kFailed:
            Finish(Error::kFailed);
            break;
        case End::kStopped:
            // BOOT, or a wake word: someone wants it to stop.
            Finish(Error::kNone);
            break;
    }
    return Action::kNone;
}

}  // namespace stories
