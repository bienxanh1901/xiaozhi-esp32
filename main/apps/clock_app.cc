#include "clock_app.h"

#include <cstdio>
#include <ctime>
#include <string>
#include <utility>

#include <esp_log.h>
#include <esp_timer.h>

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#include "language.h"
#include "material_symbols.h"
#include "settings.h"
#include "ui_helpers.h"

#define TAG "ClockApp"

namespace apps {

namespace {

constexpr int kPresetMinutes[] = {1, 3, 5, 10};
constexpr int kDefaultPreset = 2;  // 5 minutes: brushing teeth, tidying up
constexpr int kRings = 6;
constexpr int64_t kRingIntervalMs = 1500;
constexpr uint32_t kDoneColor = 0xFFB300;
constexpr uint32_t kDimText = 0x9AA5AE;
constexpr const char* kAlarmNamespace = "alarm";

// The alarm rings for a while, then gives up; put off, it rings again later.
constexpr int64_t kAlarmRingMs = 3 * 60 * 1000;
constexpr int64_t kAlarmRingIntervalMs = 2000;
constexpr int64_t kSnoozeMs = 5 * 60 * 1000;
constexpr int kAlarmMinVolume = 60;  // A low volume is raised while it rings
constexpr int kAlarmMinuteStep = 5;
constexpr uint32_t kRingColor = 0xE65100;
constexpr uint32_t kOnColor = 0x2E7D32;

// The night light: what the screen shows, the board dims it.
constexpr uint32_t kNightRgb[] = {0xFF8C1A, 0xFF4F9A, 0x3D7BFF, 0x2ECC71};
constexpr int kNightMinutes[] = {30, 60, 0};  // 0: all night
const char* NightLengthName(int i) {
    return i == 0   ? Tr("30 ph", "30 min")
           : i == 1 ? Tr("1 giờ", "1 hour")
                    : Tr("Cả đêm", "All night");
}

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

// Scaled about its centre, so it stays where it is aligned.
void CenterPivot(lv_obj_t* obj) {
    lv_obj_set_style_transform_pivot_x(obj, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(obj, lv_pct(50), 0);
}

lv_obj_t* MakeTextButton(lv_obj_t* parent, const char* text, int w, int h,
                         std::function<void()> on_click) {
    lv_obj_t* button = lv_button_create(parent);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_pad_all(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kSurface), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kAccent), LV_STATE_CHECKED);
    lv_obj_t* label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    BindClick(button, std::move(on_click));
    return button;
}

lv_obj_t* MakeMutedLabel(lv_obj_t* parent) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_color(label, lv_color_hex(kDimText), 0);
    lv_label_set_text(label, "");
    return label;
}

void SetChecked(lv_obj_t* obj, bool checked) {
    if (checked)
        lv_obj_add_state(obj, LV_STATE_CHECKED);
    else
        lv_obj_remove_state(obj, LV_STATE_CHECKED);
}

// Only on a change: each set redraws.
void SetText(lv_obj_t* label, const std::string& text) {
    if (text != lv_label_get_text(label))
        lv_label_set_text(label, text.c_str());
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
    Settings settings(kAlarmNamespace);
    alarm_.on = settings.GetInt("on", 0) != 0;
    const int minute_of_day = settings.GetInt("time", 6 * 60 + 30);
    alarm_.hour = minute_of_day / 60 % 24;
    alarm_.minute = minute_of_day % 60;
    alarm_.weekdays_only = settings.GetInt("weekdays", 0) != 0;
    night_color_ = settings.GetInt("nl_color", 0);
    if (night_color_ < 0 || night_color_ >= kNightColors)
        night_color_ = 0;
    night_length_ = settings.GetInt("nl_len", 0);
    if (night_length_ < 0 || night_length_ >= kNightLengths)
        night_length_ = 0;
    ESP_LOGI(TAG, "Alarm %s %02d:%02d%s", alarm_.on ? "on" : "off", alarm_.hour, alarm_.minute,
             alarm_.weekdays_only ? " Mon-Fri" : "");

    screen_ = MakeScreen();
    lv_obj_t* bar = MakeTopBar(screen_, MATERIAL_SYMBOLS_HOME, [this]() { on_exit_(); });

    // The pages, chosen by icons in the top bar (the battery keeps the right).
    const char* const icons[] = {MATERIAL_SYMBOLS_SCHEDULE, MATERIAL_SYMBOLS_ALARM,
                                 MATERIAL_SYMBOLS_BRIGHTNESS_6};
    for (int i = 0; i < 3; ++i) {
        const Page page = static_cast<Page>(i);
        tabs_[i] =
            MakeIconButton(bar, icons[i], 48, kTopBar - 8, [this, page]() { ShowPage(page); });
        lv_obj_set_style_bg_color(tabs_[i], lv_color_hex(kAccent), LV_STATE_CHECKED);
        lv_obj_align(tabs_[i], LV_ALIGN_LEFT_MID, kTopBarTitleLeft + i * 52, 0);
        pages_[i] = MakePage();
    }
    BuildTimerPage(pages_[0]);
    BuildAlarmPage(pages_[1]);
    BuildNightPage(pages_[2]);
    ShowPage(Page::kTimer);

    SelectPreset(kDefaultPreset);
    lv_timer_create(
        [](lv_timer_t* t) { static_cast<ClockApp*>(lv_timer_get_user_data(t))->Tick(); }, 250,
        this);
}

lv_obj_t* ClockApp::MakePage() {
    lv_obj_t* page = lv_obj_create(screen_);
    PlainBox(page);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(page, 0, kTopBar);
    lv_obj_set_size(page, LV_HOR_RES, LV_VER_RES - kTopBar);
    return page;
}

void ClockApp::BuildTimerPage(lv_obj_t* page) {
    const int width = LV_HOR_RES;
    const int height = LV_VER_RES - kTopBar;

    // The time, big, and the date under it.
    time_label_ = MakeBigLabel(page, 190);
    lv_label_set_text(time_label_, "--:--");
    lv_obj_update_layout(time_label_);
    CenterPivot(time_label_);
    lv_obj_align(time_label_, LV_ALIGN_TOP_MID, 0, 18);
    date_label_ = MakeMutedLabel(page);
    lv_obj_align(date_label_, LV_ALIGN_TOP_MID, 0, 56);

    // The timer: presets on one row; the time left, start/pause and reset below.
    const int gap = 6, margin = 8, preset_h = 38, preset_y = 84;
    const int preset_w = (width - 2 * margin - 3 * gap) / 4;
    for (int i = 0; i < 4; ++i) {
        char text[16];
        snprintf(text, sizeof(text), Tr("%d phút", "%d min"), kPresetMinutes[i]);
        presets_[i] =
            MakeTextButton(page, text, preset_w, preset_h, [this, i]() { SelectPreset(i); });
        lv_obj_set_pos(presets_[i], margin + i * (preset_w + gap), preset_y);
    }

    const int row_y = preset_y + preset_h + 8, row_h = std::min(height - row_y - 6, 140);
    timer_label_ = MakeBigLabel(page, 150);
    lv_obj_update_layout(timer_label_);
    lv_obj_set_style_transform_pivot_x(timer_label_, 0, 0);
    lv_obj_set_style_transform_pivot_y(timer_label_, lv_pct(50), 0);
    lv_obj_align(timer_label_, LV_ALIGN_TOP_LEFT, margin + 4, row_y + row_h / 2 - 16);

    lv_obj_t* reset = MakeIconButton(page, MATERIAL_SYMBOLS_REFRESH, 70, row_h, [this]() {
        countdown_.Reset();
        rings_left_ = 0;
        Tick();
    });
    lv_obj_set_pos(reset, width - margin - 70, row_y);
    lv_obj_t* start =
        MakeIconButton(page, MATERIAL_SYMBOLS_PLAY_ARROW, 70, row_h, [this]() { ToggleStart(); });
    lv_obj_set_style_bg_color(start, lv_color_hex(kOnColor), 0);
    lv_obj_set_pos(start, width - margin - 2 * 70 - gap, row_y);
    start_icon_ = lv_obj_get_child(start, 0);
}

void ClockApp::BuildAlarmPage(lv_obj_t* page) {
    const int width = LV_HOR_RES;
    // The hour on the left arrows, the minute on the right ones.
    const auto arrow = [&](const char* icon, int x, int y, std::function<void()> step) {
        lv_obj_t* button = MakeIconButton(page, icon, 56, 44, [this, step]() {
            step();
            SaveAlarm();
            ShowAlarm();
        });
        lv_obj_set_pos(button, x, y);
    };
    arrow(MATERIAL_SYMBOLS_KEYBOARD_ARROW_UP, 8, 6, [this]() { alarm_.AddHours(1); });
    arrow(MATERIAL_SYMBOLS_KEYBOARD_ARROW_DOWN, 8, 56, [this]() { alarm_.AddHours(-1); });
    arrow(MATERIAL_SYMBOLS_KEYBOARD_ARROW_UP, width - 64, 6,
          [this]() { alarm_.AddMinutes(kAlarmMinuteStep); });
    arrow(MATERIAL_SYMBOLS_KEYBOARD_ARROW_DOWN, width - 64, 56,
          [this]() { alarm_.AddMinutes(-kAlarmMinuteStep); });

    alarm_time_label_ = MakeBigLabel(page, 190);
    lv_label_set_text(alarm_time_label_, "06:30");
    lv_obj_update_layout(alarm_time_label_);
    CenterPivot(alarm_time_label_);
    lv_obj_align(alarm_time_label_, LV_ALIGN_TOP_MID, 0, 36);

    every_day_button_ = MakeTextButton(page, Tr("Mọi ngày", "Every day"), 100, 40, [this]() {
        alarm_.weekdays_only = false;
        SaveAlarm();
        ShowAlarm();
    });
    lv_obj_set_pos(every_day_button_, 8, 110);
    weekdays_button_ = MakeTextButton(page, Tr("Thứ 2-6", "Mon-Fri"), 100, 40, [this]() {
        alarm_.weekdays_only = true;
        SaveAlarm();
        ShowAlarm();
    });
    lv_obj_set_pos(weekdays_button_, 114, 110);

    alarm_switch_ = lv_switch_create(page);
    lv_obj_set_size(alarm_switch_, 64, 34);
    lv_obj_set_pos(alarm_switch_, width - 8 - 64, 113);
    lv_obj_set_ext_click_area(alarm_switch_, 10);
    lv_obj_set_style_bg_color(
        alarm_switch_, lv_color_hex(kAccent),
        static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_CHECKED);
    BindEvent(alarm_switch_, LV_EVENT_VALUE_CHANGED, [this]() {
        alarm_.on = lv_obj_has_state(alarm_switch_, LV_STATE_CHECKED);
        snooze_until_ms_ = 0;
        SaveAlarm();
        ShowAlarm();
    });

    alarm_status_label_ = MakeMutedLabel(page);
    lv_obj_set_pos(alarm_status_label_, 10, 158);
}

void ClockApp::BuildNightPage(lv_obj_t* page) {
    // A big switch, the colours, and how long it stays on.
    night_button_ = lv_button_create(page);
    lv_obj_set_size(night_button_, 124, 92);
    lv_obj_set_pos(night_button_, 8, 8);
    lv_obj_set_style_radius(night_button_, 16, 0);
    lv_obj_set_style_shadow_width(night_button_, 0, 0);
    lv_obj_t* icon = MakeIconLabel(night_button_, MATERIAL_SYMBOLS_BRIGHTNESS_6);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 10);
    night_label_ = lv_label_create(night_button_);
    lv_obj_align(night_label_, LV_ALIGN_BOTTOM_MID, 0, -10);
    BindClick(night_button_, [this]() { SetNightLight(!night_on_); });

    lv_obj_t* title = MakeMutedLabel(page);
    lv_label_set_text(title, Tr("Màu đèn", "Light color"));
    lv_obj_set_pos(title, 146, 10);
    for (int i = 0; i < kNightColors; ++i) {
        lv_obj_t* dot = lv_button_create(page);
        lv_obj_set_size(dot, 36, 36);
        lv_obj_set_pos(dot, 144 + i * 44, 44);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_shadow_width(dot, 0, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(kNightRgb[i]), 0);
        lv_obj_set_style_border_color(dot, lv_color_white(), 0);
        lv_obj_set_style_border_width(dot, 0, 0);
        lv_obj_set_style_border_width(dot, 3, LV_STATE_CHECKED);
        lv_obj_set_ext_click_area(dot, 4);
        BindClick(dot, [this, i]() {
            night_color_ = i;
            SaveAlarm();
            if (night_on_)
                SetNightLight(true);
            ShowNightLight();
        });
        color_buttons_[i] = dot;
    }

    for (int i = 0; i < kNightLengths; ++i) {
        length_buttons_[i] = MakeTextButton(page, NightLengthName(i), 96, 40, [this, i]() {
            night_length_ = i;
            SaveAlarm();
            if (night_on_)
                SetNightLight(true);  // Counts from now
            ShowNightLight();
        });
        lv_obj_set_pos(length_buttons_[i], 8 + i * 104, 110);
    }

    night_status_label_ = MakeMutedLabel(page);
    lv_obj_set_pos(night_status_label_, 10, 158);
}

void ClockApp::SetHooks(const SettingsHooks& hooks) {
    wake_up_ = hooks.wake_up;
    set_night_light_ = hooks.set_night_light;
    // No light to use: no night light page.
    if (set_night_light_)
        lv_obj_remove_flag(tabs_[2], LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(tabs_[2], LV_OBJ_FLAG_HIDDEN);
    if (!set_night_light_ && page_ == Page::kNight)
        ShowPage(Page::kTimer);
}

void ClockApp::SetTextFont(const lv_font_t* font) {
    text_font_ = font;
    if (ring_panel_ != nullptr && font != nullptr)
        lv_obj_set_style_text_font(ring_panel_, font, 0);
}

void ClockApp::ShowPage(Page page) {
    page_ = page;
    for (int i = 0; i < 3; ++i) {
        const bool shown = static_cast<int>(page) == i;
        SetChecked(tabs_[i], shown);
        if (shown)
            lv_obj_remove_flag(pages_[i], LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(pages_[i], LV_OBJ_FLAG_HIDDEN);
    }
    ShowAlarm();
    ShowNightLight();
}

void ClockApp::OnHide() {
    countdown_.Reset();
    rings_left_ = 0;
}

void ClockApp::SelectPreset(int index) {
    for (int i = 0; i < 4; ++i)
        SetChecked(presets_[i], i == index);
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

void ClockApp::SaveAlarm() {
    Settings settings(kAlarmNamespace, true);
    settings.SetInt("on", alarm_.on ? 1 : 0);
    settings.SetInt("time", alarm_.MinuteOfDay());
    settings.SetInt("weekdays", alarm_.weekdays_only ? 1 : 0);
    settings.SetInt("nl_color", night_color_);
    settings.SetInt("nl_len", night_length_);
}

void ClockApp::ShowAlarm() {
    char text[8];
    snprintf(text, sizeof(text), "%02d:%02d", alarm_.hour, alarm_.minute);
    SetText(alarm_time_label_, text);
    lv_obj_set_style_text_color(alarm_time_label_, lv_color_hex(alarm_.on ? 0xFFFFFF : kDimText),
                                0);
    SetChecked(alarm_switch_, alarm_.on);
    SetChecked(every_day_button_, !alarm_.weekdays_only);
    SetChecked(weekdays_button_, alarm_.weekdays_only);

    std::time_t seconds = std::time(nullptr);
    std::tm local = {};
    localtime_r(&seconds, &local);
    std::string status;
    if (!alarm_.on)
        status = Tr("Báo thức đang tắt", "The alarm is off");
    else if (!ClockIsSet(local))
        status = Tr("Chưa có giờ (cần WiFi)", "No time yet (needs WiFi)");
    else if (snooze_until_ms_ != 0)
        status = Tr("Sẽ báo lại sau ít phút", "Rings again in a few minutes");
    else
        status = RingsIn(alarm_.MinutesUntil(local), InEnglish());
    SetText(alarm_status_label_, status);
}

void ClockApp::BuildRingPanel() {
    // Made when it first rings, so it is over everything else on the top layer.
    ring_panel_ = lv_obj_create(lv_layer_top());
    PlainBox(ring_panel_);
    lv_obj_set_size(ring_panel_, LV_HOR_RES, LV_VER_RES);
    lv_obj_set_style_bg_color(ring_panel_, lv_color_hex(kRingColor), 0);
    lv_obj_set_style_bg_opa(ring_panel_, LV_OPA_COVER, 0);
    lv_obj_add_flag(ring_panel_, LV_OBJ_FLAG_CLICKABLE);  // Nothing under it is touched
    if (text_font_ != nullptr)
        lv_obj_set_style_text_font(ring_panel_, text_font_, 0);
    lv_obj_set_style_text_color(ring_panel_, lv_color_white(), 0);

    lv_obj_t* icon = MakeIconLabel(ring_panel_, MATERIAL_SYMBOLS_ALARM);
    lv_obj_set_style_transform_scale(icon, 256 * 2, 0);
    CenterPivot(icon);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 26);
    ring_time_label_ = MakeBigLabel(ring_panel_, 200);
    lv_label_set_text(ring_time_label_, "06:30");
    lv_obj_update_layout(ring_time_label_);
    CenterPivot(ring_time_label_);
    lv_obj_align(ring_time_label_, LV_ALIGN_TOP_MID, 0, 104);

    lv_obj_t* snooze = MakeTextButton(ring_panel_, Tr("Báo lại 5 phút", "Snooze 5 min"), 168, 56,
                                      [this]() { StopRinging(true); });
    lv_obj_align(snooze, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_t* stop =
        MakeTextButton(ring_panel_, Tr("Tắt", "Stop"), 120, 56, [this]() { StopRinging(false); });
    lv_obj_set_style_bg_color(stop, lv_color_hex(kOnColor), 0);
    lv_obj_align(stop, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
}

void ClockApp::StartRinging() {
    ESP_LOGI(TAG, "Alarm ringing");
    const int64_t now = NowMs();
    ringing_ = true;
    ring_until_ms_ = now + kAlarmRingMs;
    next_alarm_ring_ms_ = now;
    snooze_until_ms_ = 0;
    if (wake_up_)
        wake_up_();
    if (night_on_)
        SetNightLight(false);  // Morning
    auto* codec = Board::GetInstance().GetAudioCodec();
    if (codec->output_volume() < kAlarmMinVolume) {
        volume_before_ring_ = codec->output_volume();
        codec->SetOutputVolume(kAlarmMinVolume);
    }
    if (ring_panel_ == nullptr)
        BuildRingPanel();
    std::time_t seconds = std::time(nullptr);
    std::tm local = {};
    localtime_r(&seconds, &local);
    char text[8];
    snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
    lv_label_set_text(ring_time_label_, text);
    lv_obj_move_foreground(ring_panel_);
    lv_obj_remove_flag(ring_panel_, LV_OBJ_FLAG_HIDDEN);
}

void ClockApp::StopRinging(bool snooze) {
    ESP_LOGI(TAG, "Alarm %s", snooze ? "put off" : "stopped");
    ringing_ = false;
    snooze_until_ms_ = snooze ? NowMs() + kSnoozeMs : 0;
    if (volume_before_ring_ >= 0) {
        Board::GetInstance().GetAudioCodec()->SetOutputVolume(volume_before_ring_);
        volume_before_ring_ = -1;
    }
    if (ring_panel_ != nullptr)
        lv_obj_add_flag(ring_panel_, LV_OBJ_FLAG_HIDDEN);
    ShowAlarm();
}

int ClockApp::SecondsToNextRing() const {
    if (ringing_)
        return 0;
    int seconds = -1;
    if (snooze_until_ms_ != 0) {
        const int64_t left_ms = snooze_until_ms_ - NowMs();
        seconds = left_ms > 0 ? static_cast<int>(left_ms / 1000) : 0;
    }
    std::time_t now = std::time(nullptr);
    std::tm local = {};
    localtime_r(&now, &local);
    const int minutes = ClockIsSet(local) ? alarm_.MinutesUntil(local) : -1;
    if (minutes > 0) {
        const int alarm_seconds = minutes * 60 - local.tm_sec;
        if (seconds < 0 || alarm_seconds < seconds)
            seconds = alarm_seconds;
    }
    return seconds;
}

void ClockApp::SetNightLight(bool on) {
    night_on_ = on;
    const int minutes = kNightMinutes[night_length_];
    night_off_ms_ = on && minutes > 0 ? NowMs() + int64_t{minutes} * 60 * 1000 : 0;
    ESP_LOGI(TAG, "Night light %s", on ? "on" : "off");
    if (set_night_light_)
        set_night_light_(on, kNightRgb[night_color_]);
    ShowNightLight();
}

void ClockApp::ShowNightLight() {
    lv_obj_set_style_bg_color(night_button_,
                              lv_color_hex(night_on_ ? kNightRgb[night_color_] : kSurface), 0);
    SetText(night_label_, night_on_ ? Tr("Đang bật", "On") : Tr("Bật đèn", "Turn on"));
    for (int i = 0; i < kNightColors; ++i)
        SetChecked(color_buttons_[i], i == night_color_);
    for (int i = 0; i < kNightLengths; ++i)
        SetChecked(length_buttons_[i], i == night_length_);

    std::string status;
    if (!night_on_) {
        status = Tr("Đèn đang tắt", "The light is off");
    } else if (night_off_ms_ != 0) {
        const int64_t left = night_off_ms_ - NowMs();
        char text[40];
        snprintf(text, sizeof(text), Tr("Tắt sau %d phút", "Off in %d min"),
                 static_cast<int>((left > 0 ? left : 0) / 60000 + 1));
        status = text;
    } else {
        status = alarm_.on ? Tr("Sáng đến khi báo thức reo", "On until the alarm rings")
                           : Tr("Sáng đến khi tắt", "On until turned off");
    }
    SetText(night_status_label_, status);
}

void ClockApp::TickAlarm(int64_t now, const std::tm& local, bool clock_set) {
    if (ringing_) {
        if (now >= next_alarm_ring_ms_) {
            Ring();
            next_alarm_ring_ms_ = now + kAlarmRingIntervalMs;
        }
        if (now >= ring_until_ms_)
            StopRinging(false);
        return;
    }
    if (snooze_until_ms_ != 0 && now >= snooze_until_ms_) {
        StartRinging();
        return;
    }
    if (clock_set && alarm_.Due(local)) {
        // Once in its minute, even if stopped within it.
        const int minute = local.tm_yday * 24 * 60 + local.tm_hour * 60 + local.tm_min;
        if (minute != last_rung_minute_) {
            last_rung_minute_ = minute;
            StartRinging();
        }
    }
}

void ClockApp::Tick() {
    const int64_t now = NowMs();
    std::time_t seconds = std::time(nullptr);
    std::tm local = {};
    localtime_r(&seconds, &local);
    const bool clock_set = ClockIsSet(local);

    TickAlarm(now, local, clock_set);
    if (night_on_ && night_off_ms_ != 0 && now >= night_off_ms_)
        SetNightLight(false);

    const bool shown = lv_screen_active() == screen_;
    if (shown && page_ == Page::kAlarm)
        ShowAlarm();
    if (shown && page_ == Page::kNight)
        ShowNightLight();
    if (!shown && rings_left_ == 0 && !countdown_.running())
        return;

    if (clock_set) {
        char text[8];
        snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
        SetText(time_label_, text);
        SetText(date_label_, InEnglish() ? EnglishDate(local) : VietnameseDate(local));
    } else {
        SetText(time_label_, "--:--");
        SetText(date_label_, Tr("Chưa có giờ (cần WiFi)", "No time yet (needs WiFi)"));
    }
    TickTimer(now);
}

void ClockApp::TickTimer(int64_t now) {
    const bool finished = countdown_.Finished(now);
    if (finished && !was_finished_) {
        rings_left_ = kRings;
        next_ring_ms_ = now;
    }
    was_finished_ = finished;
    if (rings_left_ > 0 && !ringing_ && now >= next_ring_ms_) {
        Ring();
        --rings_left_;
        next_ring_ms_ = now + kRingIntervalMs;
    }

    if (finished) {
        // 00:00 blinks while it rings (the big font has no Vietnamese letters).
        SetText(timer_label_, "00:00");
        const bool on = rings_left_ == 0 || (now / 500) % 2 == 0;
        lv_obj_set_style_text_color(timer_label_, lv_color_hex(on ? kDoneColor : kBackground), 0);
    } else {
        SetText(timer_label_, FormatMinSec(countdown_.RemainingMs(now)));
        lv_obj_set_style_text_color(timer_label_, lv_color_white(), 0);
    }
    lv_label_set_text(start_icon_, countdown_.running() && !finished ? MATERIAL_SYMBOLS_PAUSE
                                                                     : MATERIAL_SYMBOLS_PLAY_ARROW);
}

}  // namespace apps
