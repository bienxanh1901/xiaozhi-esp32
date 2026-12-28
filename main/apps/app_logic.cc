#include "app_logic.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace apps {

// ---- Clock ----

void Countdown::Set(int64_t duration_ms) {
    duration_ms_ = std::max<int64_t>(duration_ms, 0);
    Reset();
}

void Countdown::Start(int64_t now_ms) {
    if (running_ || left_ms_ == 0)
        return;
    end_ms_ = now_ms + left_ms_;
    running_ = true;
}

void Countdown::Pause(int64_t now_ms) {
    if (!running_)
        return;
    left_ms_ = RemainingMs(now_ms);
    running_ = false;
}

void Countdown::Reset() {
    left_ms_ = duration_ms_;
    running_ = false;
}

int64_t Countdown::RemainingMs(int64_t now_ms) const {
    if (!running_)
        return left_ms_;
    return std::max<int64_t>(end_ms_ - now_ms, 0);
}

std::string FormatMinSec(int64_t ms) {
    const int64_t seconds = (std::max<int64_t>(ms, 0) + 999) / 1000;
    char text[16];
    std::snprintf(text, sizeof(text), "%02d:%02d", static_cast<int>(seconds / 60),
                  static_cast<int>(seconds % 60));
    return text;
}

std::string VietnameseDate(const std::tm& time) {
    static const char* const kDays[] = {"Chủ nhật", "Thứ hai", "Thứ ba", "Thứ tư",
                                        "Thứ năm",  "Thứ sáu", "Thứ bảy"};
    const int day = time.tm_wday >= 0 && time.tm_wday < 7 ? time.tm_wday : 0;
    char text[48];
    std::snprintf(text, sizeof(text), "%s, %02d/%02d/%d", kDays[day], time.tm_mday, time.tm_mon + 1,
                  time.tm_year + 1900);
    return text;
}

std::string EnglishDate(const std::tm& time) {
    static const char* const kDays[] = {"Sunday",   "Monday", "Tuesday", "Wednesday",
                                        "Thursday", "Friday", "Saturday"};
    static const char* const kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    const int day = time.tm_wday >= 0 && time.tm_wday < 7 ? time.tm_wday : 0;
    const int month = time.tm_mon >= 0 && time.tm_mon < 12 ? time.tm_mon : 0;
    char text[48];
    std::snprintf(text, sizeof(text), "%s, %d %s %d", kDays[day], time.tm_mday, kMonths[month],
                  time.tm_year + 1900);
    return text;
}

bool ClockIsSet(const std::tm& time) { return time.tm_year + 1900 >= 2024; }

// ---- Draw ----

namespace {

void PaintDot(uint16_t* pixels, int width, int height, int stride, int cx, int cy, int radius,
              uint16_t color, PaintArea& area) {
    const int x1 = std::max(cx - radius, 0), x2 = std::min(cx + radius, width - 1);
    const int y1 = std::max(cy - radius, 0), y2 = std::min(cy + radius, height - 1);
    if (x1 > x2 || y1 > y2)
        return;
    const int r2 = radius * radius + radius;  // A rounder small dot than r*r
    for (int y = y1; y <= y2; ++y) {
        uint16_t* row = pixels + static_cast<size_t>(y) * stride;
        for (int x = x1; x <= x2; ++x) {
            const int dx = x - cx, dy = y - cy;
            if (dx * dx + dy * dy <= r2)
                row[x] = color;
        }
    }
    if (area.empty()) {
        area = {x1, y1, x2, y2};
    } else {
        area = {std::min(area.x1, x1), std::min(area.y1, y1), std::max(area.x2, x2),
                std::max(area.y2, y2)};
    }
}

}  // namespace

PaintArea PaintStroke(uint16_t* pixels, int width, int height, int stride, int x0, int y0, int x1,
                      int y1, int radius, uint16_t color) {
    PaintArea area;
    radius = std::max(radius, 0);
    // Dots at most half a radius apart, so the stroke has no gaps.
    const int dx = x1 - x0, dy = y1 - y0;
    const int length = std::max(std::abs(dx), std::abs(dy));
    const int spacing = std::max(radius / 2, 1);
    const int steps = std::max(length / spacing, 1);
    for (int i = 0; i <= steps; ++i) {
        const int x = x0 + dx * i / steps;
        const int y = y0 + dy * i / steps;
        PaintDot(pixels, width, height, stride, x, y, radius, color, area);
    }
    return area;
}

// ---- Piano ----

double PianoFrequency(int key) {
    // C D E F G A B C: semitones above C4.
    static const int kSemitones[kPianoKeys] = {0, 2, 4, 5, 7, 9, 11, 12};
    key = std::clamp(key, 0, kPianoKeys - 1);
    return 261.6256 * std::pow(2.0, kSemitones[key] / 12.0);
}

namespace {
constexpr double kNoteSeconds = 0.9;
constexpr double kAttackSeconds = 0.005;
constexpr double kReleaseSeconds = 0.04;  // Fades to silence: no click at the end
constexpr double kDecayPerSecond = 3.5;
constexpr float kVolume = 0.32f * 32767 / 1.65f;  // Leaves room for the harmonics

constexpr int kTableBits = 10;
constexpr int kTableSize = 1 << kTableBits;

const float* SineTable() {
    static const std::array<float, kTableSize> table = []() {
        std::array<float, kTableSize> t{};
        for (int i = 0; i < kTableSize; ++i) {
            t[i] = static_cast<float>(std::sin(2 * 3.14159265358979323846 * i / kTableSize));
        }
        return t;
    }();
    return table.data();
}
}  // namespace

PianoNote::PianoNote(double frequency, int sample_rate) {
    sample_rate = std::max(sample_rate, 1);
    phase_step_ = static_cast<uint32_t>(frequency / sample_rate * 4294967296.0);
    decay_ = static_cast<float>(std::exp(-kDecayPerSecond / sample_rate));
    attack_ = std::max<size_t>(static_cast<size_t>(kAttackSeconds * sample_rate), 1);
    release_ = std::max<size_t>(static_cast<size_t>(kReleaseSeconds * sample_rate), 1);
    length_ = static_cast<size_t>(kNoteSeconds * sample_rate);
    SineTable();  // Fills the table now, not mid-note
}

size_t PianoNote::Render(int16_t* out, size_t count) {
    const float* sine = SineTable();
    constexpr int kShift = 32 - kTableBits;
    const size_t n = std::min(count, length_ - std::min(position_, length_));
    for (size_t i = 0; i < n; ++i, ++position_) {
        float level = envelope_;
        if (position_ < attack_)
            level *= static_cast<float>(position_) / attack_;
        const size_t left = length_ - position_;
        if (left < release_)
            level *= static_cast<float>(left - 1) / release_;
        // The 2nd and 3rd harmonics: the phase times 2 and 3, wrapping round.
        const float wave = sine[phase_ >> kShift] + 0.45f * sine[(phase_ * 2) >> kShift] +
                           0.2f * sine[(phase_ * 3) >> kShift];
        out[i] = static_cast<int16_t>(kVolume * level * wave);
        phase_ += phase_step_;
        envelope_ *= decay_;
    }
    return n;
}

}  // namespace apps
