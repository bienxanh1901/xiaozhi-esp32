// Host test for main/apps/app_logic.cc; built and run by test_app_logic.py.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "app_logic.h"

using namespace apps;

static int failures = 0;
#define CHECK(cond)                                          \
    do {                                                     \
        if (!(cond)) {                                       \
            printf("FAILED line %d: %s\n", __LINE__, #cond); \
            ++failures;                                      \
        }                                                    \
    } while (0)
#define CHECK_EQ(actual, expected)                                                       \
    do {                                                                                 \
        const std::string a = (actual), e = (expected);                                  \
        if (a != e) {                                                                    \
            printf("FAILED line %d: %s is \"%s\", expected \"%s\"\n", __LINE__, #actual, \
                   a.c_str(), e.c_str());                                                \
            ++failures;                                                                  \
        }                                                                                \
    } while (0)

static void TestCountdown() {
    Countdown c;
    CHECK(!c.Finished(0));  // Nothing set
    c.Set(60000);
    CHECK(!c.running());
    CHECK(c.RemainingMs(5000) == 60000);  // Stopped: the time does not move
    c.Start(1000);
    CHECK(c.running());
    CHECK(c.RemainingMs(11000) == 50000);
    c.Pause(21000);
    CHECK(!c.running());
    CHECK(c.RemainingMs(99000) == 40000);
    c.Start(100000);
    CHECK(c.RemainingMs(139999) == 1);
    CHECK(!c.Finished(139999));
    CHECK(c.RemainingMs(150000) == 0);
    CHECK(c.Finished(150000));
    c.Reset();
    CHECK(!c.running());
    CHECK(c.RemainingMs(0) == 60000);
    c.Set(-5);
    CHECK(c.duration_ms() == 0);
    c.Start(0);
    CHECK(!c.running());  // Nothing to count down
}

static void TestFormat() {
    CHECK_EQ(FormatMinSec(0), "00:00");
    CHECK_EQ(FormatMinSec(1), "00:01");
    CHECK_EQ(FormatMinSec(1000), "00:01");
    CHECK_EQ(FormatMinSec(1001), "00:02");
    CHECK_EQ(FormatMinSec(300000), "05:00");
    CHECK_EQ(FormatMinSec(-20), "00:00");

    std::tm time = {};
    time.tm_year = 2026 - 1900;
    time.tm_mon = 10;
    time.tm_mday = 20;
    time.tm_wday = 5;
    CHECK_EQ(VietnameseDate(time), "Thứ sáu, 20/11/2026");
    CHECK_EQ(EnglishDate(time), "Friday, 20 Nov 2026");
    time.tm_wday = 0;
    CHECK_EQ(VietnameseDate(time), "Chủ nhật, 20/11/2026");
    CHECK(ClockIsSet(time));
    time.tm_year = 70;
    CHECK(!ClockIsSet(time));
}

static void TestPaint() {
    const int w = 40, h = 30, stride = 44;
    std::vector<uint16_t> image(stride * h, 0);
    PaintArea area = PaintStroke(image.data(), w, h, stride, 10, 10, 30, 10, 3, 0xF800);
    CHECK(!area.empty());
    CHECK(area.x1 == 7 && area.x2 == 33 && area.y1 == 7 && area.y2 == 13);
    for (int x = 10; x <= 30; ++x)
        CHECK(image[10 * stride + x] == 0xF800);  // No gaps
    CHECK(image[10 * stride + 35] == 0);
    CHECK(image[20 * stride + 20] == 0);

    // Clipped at the edges, and nothing written past a row's width.
    std::fill(image.begin(), image.end(), 0);
    area = PaintStroke(image.data(), w, h, stride, -5, -5, -5, -5, 8, 1);
    CHECK(area.x1 == 0 && area.y1 == 0 && area.x2 == 3 && area.y2 == 3);
    area = PaintStroke(image.data(), w, h, stride, 39, 29, 39, 29, 4, 1);
    CHECK(area.x2 == w - 1 && area.y2 == h - 1);
    for (int y = 0; y < h; ++y)
        for (int x = w; x < stride; ++x)
            CHECK(image[y * stride + x] == 0);
    area = PaintStroke(image.data(), w, h, stride, 100, 100, 120, 120, 3, 1);
    CHECK(area.empty());

    // A single tap paints a dot.
    std::fill(image.begin(), image.end(), 0);
    PaintStroke(image.data(), w, h, stride, 20, 15, 20, 15, 0, 7);
    CHECK(image[15 * stride + 20] == 7);
}

static void TestPiano() {
    CHECK(std::fabs(PianoFrequency(0) - 261.63) < 0.01);
    CHECK(std::fabs(PianoFrequency(5) - 440.0) < 0.01);
    CHECK(std::fabs(PianoFrequency(7) - 523.25) < 0.01);
    for (int k = 1; k < kPianoKeys; ++k)
        CHECK(PianoFrequency(k) > PianoFrequency(k - 1));

    PianoNote note(PianoFrequency(0), 16000);
    std::vector<int16_t> all;
    int16_t chunk[480];
    size_t n;
    while ((n = note.Render(chunk, 480)) > 0)
        all.insert(all.end(), chunk, chunk + n);
    CHECK(note.done());
    CHECK(all.size() > 8000 && all.size() < 20000);
    int peak = 0;
    for (int16_t s : all)
        peak = std::max(peak, std::abs(static_cast<int>(s)));
    CHECK(peak > 5000 && peak < 32767);  // Loud, never clipping
    CHECK(std::abs(all.front()) < 200);  // The attack starts quiet
    CHECK(std::abs(all.back()) < 200);   // and the end is silent
    CHECK(note.Render(chunk, 480) == 0);
}

int main() {
    TestCountdown();
    TestFormat();
    TestPaint();
    TestPiano();
    if (failures == 0)
        printf("All app logic tests passed\n");
    return failures == 0 ? 0 : 1;
}
