#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The rules of the Stories app: shelves, favorites, and what plays when. Plain
// C++ with no LVGL or ESP-IDF, so the host tests can check them
// (scripts/tests/story_logic_test.cc).
namespace stories {

// A group of stories on the first page, as indexes into the catalogue.
struct Shelf {
    enum class Kind { kFavorites, kFamous, kLegends, kEnglish, kLetter };
    Kind kind = Kind::kLetter;
    char letter = 0;  // kLetter: 'A'..'Z', or '#' for anything else
    std::vector<int> stories;
};

// Every shelf but the favorites. `titles` are normalized (lowercase, no
// accents). The first `famous` are also on a shelf of their own; from
// `first_english` on they are English; "su tich ..." (legends of how things
// came to be) are many and get a shelf; the rest go by first letter.
std::vector<Shelf> BuildShelves(const std::vector<std::string>& titles, int famous,
                                int first_english);

// Favorite stories, kept as hashes of their file names: short enough for NVS,
// and still right when the catalogue changes order.
class Favorites {
public:
    static constexpr size_t kMax = 50;

    static uint32_t Hash(const char* file);
    void Load(const std::string& text);
    std::string Save() const;
    bool Contains(uint32_t hash) const;
    // Adds or removes. Returns false when full, with nothing changed.
    bool Toggle(uint32_t hash);

private:
    std::vector<uint32_t> hashes_;
};

// How the last playback ended.
enum class End { kNone, kCompleted, kFailed, kStopped };

// Plays stories from a queue: waits for the network and for the previous sound
// to wind down, and with a sleep timer goes on to the next story until the time
// is up. The owner calls Step() regularly and does what it returns.
class Teller {
public:
    enum class Phase { kIdle, kWaiting, kOpening, kPlaying };
    enum class Error { kNone, kNoNetwork, kFailed };
    enum class Action { kNone, kPlay, kStop };

    struct Input {
        int64_t now_ms = 0;
        bool online = false;   // The network is up
        bool idle = false;     // The device could start a playback
        bool playing = false;  // The story is playing
        End end = End::kNone;  // How the playback ended, kNone since kPlay
    };

    static constexpr int64_t kWaitMs = 60 * 1000;
    static constexpr int64_t kOpenMs = 35 * 1000;

    // The owner stops whatever plays before Start() and Skip().
    void Start(std::vector<int> queue, int position, int64_t now_ms);
    void Skip(int step, int64_t now_ms);  // Wraps around
    void Stop();                          // The owner also stops the playback
    // 0 plays one story; otherwise story after story for that many minutes,
    // counted from now, or from the first story to play.
    void SetMinutes(int minutes, int64_t now_ms);
    Action Step(const Input& in);

    Phase phase() const { return phase_; }
    Error error() const { return error_; }
    int minutes() const { return minutes_; }
    // Milliseconds until the timer stops the story; 0 when it is not running.
    int64_t RemainingMs(int64_t now_ms) const;
    // The story playing, or the last one; -1 before the first.
    int Current() const;
    bool Active() const { return phase_ != Phase::kIdle; }
    // From the first sound to the end, also in the gap between two stories.
    bool Telling() const { return Active() && told_; }

private:
    std::vector<int> queue_;
    int position_ = 0;
    Phase phase_ = Phase::kIdle;
    Error error_ = Error::kNone;
    int minutes_ = 0;
    int64_t since_ms_ = 0;     // When the phase started
    int64_t deadline_ms_ = 0;  // The sleep timer, 0 when not running
    bool told_ = false;

    void Enter(Phase phase, int64_t now_ms);
    void Finish(Error error);
};

}  // namespace stories
