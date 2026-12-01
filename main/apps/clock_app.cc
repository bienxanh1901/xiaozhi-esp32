#include "clock_app.h"

#include <ctime>
#include <string>
#include <utility>

#include <esp_timer.h>

#include "application.h"
#include "assets/lang_config.h"
#include "material_symbols.h"
#include "ui_helpers.h"

namespace apps {

namespace {

constexpr int kPresetMinutes[] = {1, 3, 5, 10};
constexpr int kDefaultPreset = 2;  // 5 minutes: brushing teeth, tidying up
constexpr int kRings = 6;
constexpr int64_t kRingIntervalMs = 1500;
constexpr uint32_t kDoneColor = 0xFFB300;
constexpr uint32_t kDimText = 0x9AA5AE;

int64_t NowMs() { return esp_timer_get_time() / 1000; }

const lv_font_t* BigFont() {
#if LV_FONT_MONTSERRAT_28
    return &lv_font_montserrat_28;
#else
    return nullptr;
#endif
}

lv_obj_t* MakeBigLabel(lv_obj_t* parent, int scale_percent) {
    lv_obj_t* label = lv_label_create(parent);
    if (const lv_font_t* font = BigFont())
        lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_transform_scale(label, 256 * scale_percent / 100, 0);
    return label;
}

// Ringing while a conversation has the speaker would talk over it.
void Ring() {
    auto& app = Application::GetInstance();
    app.Schedule([&app]() {
        if (app.GetDeviceState() == kDeviceStateIdle)
            app.PlaySound(Lang::Sounds::OGG_SUCCESS);
    });
}

}  // namespace

ClockApp::ClockApp(std::function<void()> on_exit) : on_exit_(std::move(on_exit)) {
    screen_ = MakeScreen();
    const int width = LV_HOR_RES;

    lv_obj_t* bar = MakeTopBar(screen_, MATERIAL_SYMBOLS_HOME, [this]() { on_exit_(); });
    lv_obj_t* title = lv_label_create(bar);
    lv_label_set_text(title, "Đồng hồ");
    lv_obj_align(title, LV_ALIGN_LEFT_MID, kTopBarTitleLeft, 0);

    // The time, big, and the date under it. Scaled about the label's centre.
    time_label_ = MakeBigLabel(screen_, 190);
    lv_label_set_text(time_label_, "--:--");
    lv_obj_update_layout(time_label_);
    lv_obj_set_style_transform_pivot_x(time_label_, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(time_label_, lv_pct(50), 0);
    lv_obj_align(time_label_, LV_ALIGN_TOP_MID, 0, 74);
    date_label_ = lv_label_create(screen_);
    lv_obj_set_style_text_color(date_label_, lv_color_hex(kDimText), 0);
    lv_obj_align(date_label_, LV_ALIGN_TOP_MID, 0, 112);

    // The timer: presets on one row; the time left, start/pause and reset below.
    const int gap = 6, margin = 8, preset_h = 38, preset_y = 140;
    const int preset_w = (width - 2 * margin - 3 * gap) / 4;
    for (int i = 0; i < 4; ++i) {
        lv_obj_t* button = lv_button_create(screen_);
        lv_obj_set_size(button, preset_w, preset_h);
        lv_obj_set_pos(button, margin + i * (preset_w + gap), preset_y);
        lv_obj_set_style_radius(button, 10, 0);
        lv_obj_set_style_shadow_width(button, 0, 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(kSurface), 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(kAccent), LV_STATE_CHECKED);
        lv_obj_t* label = lv_label_create(button);
        lv_label_set_text_fmt(label, "%d phút", kPresetMinutes[i]);
        lv_obj_center(label);
        BindClick(button, [this, i]() { SelectPreset(i); });
        presets_[i] = button;
    }

    const int row_y = preset_y + preset_h + 8, row_h = 240 - row_y - 6;
    timer_label_ = MakeBigLabel(screen_, 150);
    lv_obj_update_layout(timer_label_);
    lv_obj_set_style_transform_pivot_x(timer_label_, 0, 0);
    lv_obj_set_style_transform_pivot_y(timer_label_, lv_pct(50), 0);
    lv_obj_align(timer_label_, LV_ALIGN_TOP_LEFT, margin + 4, row_y + row_h / 2 - 16);

    lv_obj_t* reset = MakeIconButton(screen_, MATERIAL_SYMBOLS_REFRESH, 70, row_h, [this]() {
        countdown_.Reset();
        rings_left_ = 0;
        Tick();
    });
    lv_obj_set_pos(reset, width - margin - 70, row_y);
    lv_obj_t* start = MakeIconButton(screen_, MATERIAL_SYMBOLS_PLAY_ARROW, 70, row_h,
                                     [this]() { ToggleStart(); });
    lv_obj_set_style_bg_color(start, lv_color_hex(0x2E7D32), 0);
    lv_obj_set_pos(start, width - margin - 2 * 70 - gap, row_y);
    start_icon_ = lv_obj_get_child(start, 0);

    SelectPreset(kDefaultPreset);
    lv_timer_create(
        [](lv_timer_t* t) { static_cast<ClockApp*>(lv_timer_get_user_data(t))->Tick(); }, 250,
        this);
}

void ClockApp::OnHide() {
    countdown_.Reset();
    rings_left_ = 0;
}

void ClockApp::SelectPreset(int index) {
    for (int i = 0; i < 4; ++i) {
        if (i == index) {
            lv_obj_add_state(presets_[i], LV_STATE_CHECKED);
        } else {
            lv_obj_remove_state(presets_[i], LV_STATE_CHECKED);
        }
    }
    countdown_.Set(int64_t{kPresetMinutes[index]} * 60 * 1000);
    rings_left_ = 0;
    Tick();
}

void ClockApp::ToggleStart() {
    const int64_t now = NowMs();
    if (countdown_.running()) {
        countdown_.Pause(now);
    } else {
        if (countdown_.Finished(now))
            countdown_.Reset();  // Again, from the top
        rings_left_ = 0;
        countdown_.Start(now);
    }
    Tick();
}

void ClockApp::Tick() {
    if (lv_screen_active() != screen_ && rings_left_ == 0 && !countdown_.running())
        return;
    const int64_t now = NowMs();

    std::time_t seconds = std::time(nullptr);
    std::tm local = {};
    localtime_r(&seconds, &local);
    if (ClockIsSet(local)) {
        lv_label_set_text_fmt(time_label_, "%02d:%02d", local.tm_hour, local.tm_min);
        lv_label_set_text(date_label_, VietnameseDate(local).c_str());
    } else {
        lv_label_set_text(time_label_, "--:--");
        lv_label_set_text(date_label_, "Chưa có giờ (cần WiFi)");
    }

    const bool finished = countdown_.Finished(now);
    if (finished && !was_finished_) {
        rings_left_ = kRings;
        next_ring_ms_ = now;
    }
    was_finished_ = finished;
    if (rings_left_ > 0 && now >= next_ring_ms_) {
        Ring();
        --rings_left_;
        next_ring_ms_ = now + kRingIntervalMs;
    }

    if (finished) {
        // 00:00 blinks while it rings (the big font has no Vietnamese letters).
        lv_label_set_text(timer_label_, "00:00");
        const bool on = rings_left_ == 0 || (now / 500) % 2 == 0;
        lv_obj_set_style_text_color(timer_label_, lv_color_hex(on ? kDoneColor : kBackground), 0);
    } else {
        lv_label_set_text(timer_label_, FormatMinSec(countdown_.RemainingMs(now)).c_str());
        lv_obj_set_style_text_color(timer_label_, lv_color_white(), 0);
    }
    lv_label_set_text(start_icon_, countdown_.running() && !finished ? MATERIAL_SYMBOLS_PAUSE
                                                                     : MATERIAL_SYMBOLS_PLAY_ARROW);
}

}  // namespace apps
