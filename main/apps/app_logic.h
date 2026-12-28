#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <string>

// The parts of the Clock, Draw and Piano apps that need no LVGL or audio
// service, so the host tests in scripts/tests can check them.
namespace apps {

// ---- Clock ----

// A countdown timer on a millisecond clock (e.g. esp_timer_get_time() / 1000).
class Countdown {
public:
    // Stops and sets the time to count down from.
    void Set(int64_t duration_ms);
    void Start(int64_t now_ms);
    void Pause(int64_t now_ms);
    // Back to the full duration, stopped.
    void Reset();

    int64_t duration_ms() const { return duration_ms_; }
    bool running() const { return running_; }
    int64_t RemainingMs(int64_t now_ms) const;
    bool Finished(int64_t now_ms) const { return duration_ms_ > 0 && RemainingMs(now_ms) == 0; }

private:
    int64_t duration_ms_ = 0;
    int64_t left_ms_ = 0;  // When paused
    int64_t end_ms_ = 0;   // When running
    bool running_ = false;
};

// "MM:SS", rounding up so the last second shows 00:01 and not 00:00.
std::string FormatMinSec(int64_t ms);
// "Thứ sáu, 20/11/2026".
std::string VietnameseDate(const std::tm& time);
// "Friday, 20 Nov 2026".
std::string EnglishDate(const std::tm& time);
// True once the clock has been set (from the server), not still near 1970.
bool ClockIsSet(const std::tm& time);

// ---- Draw ----

struct PaintArea {
    int x1 = 0, y1 = 0, x2 = -1, y2 = -1;  // Inclusive; empty when x2 < x1
    bool empty() const { return x2 < x1 || y2 < y1; }
};

// Paints a stroke of round dots of `radius` from (x0, y0) to (x1, y1) into an
// RGB565 image `width` x `height` with `stride` pixels per row, clipped to the
// image. Returns the changed area.
PaintArea PaintStroke(uint16_t* pixels, int width, int height, int stride, int x0, int y0, int x1,
                      int y1, int radius, uint16_t color);

// ---- Piano ----

inline constexpr int kPianoKeys = 8;  // C4 to C5, the white keys
double PianoFrequency(int key);

// One note: a few harmonics with a short attack and a decay, ending in silence.
// Cheap per sample (a sine table and float math: the ESP32-S3's FPU has no
// doubles), so making it takes little of the CPU the touch UI needs.
class PianoNote {
public:
    PianoNote(double frequency, int sample_rate);
    // Writes up to `count` samples; returns how many (0 once the note is over).
    size_t Render(int16_t* out, size_t count);
    bool done() const { return position_ >= length_; }

private:
    uint32_t phase_ = 0;  // A full turn is 2^32
    uint32_t phase_step_;
    float envelope_ = 1.0f;  // The decay, before the attack and release ramps
    float decay_;            // Per sample
    size_t attack_;          // Samples
    size_t release_;         // Samples
    size_t length_;
    size_t position_ = 0;
};

}  // namespace apps
