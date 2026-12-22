#pragma once

#include <functional>

#include <lvgl.h>

#include "alarm_logic.h"
#include "app_logic.h"
#include "settings_app.h"

namespace apps {

/**
 * The Clock app, in three pages chosen in the top bar:
 *  - the time and date (from the server's clock, once set) and a countdown
 *    timer with 1, 3, 5 and 10 minute presets that rings when it ends;
 *  - a daily alarm, every day or Monday to Friday. It rings over whatever is
 *    on screen, lights the screen if the board sleeps, and goes on for a few
 *    minutes unless stopped or put off for five;
 *  - a night light in the board's RGB light, in four colours, for 30 minutes,
 *    an hour or all night (until the alarm rings).
 * The alarm and the night light keep working with the app closed; their
 * settings are saved in NVS "alarm". Everything runs in the LVGL context.
 */
class ClockApp {
public:
    explicit ClockApp(std::function<void()> on_exit);

    lv_obj_t* screen() const { return screen_; }
    void SetHooks(const SettingsHooks& hooks);
    // The theme's text font, for the alarm's panel: the top layer is no
    // screen and does not get it on its own.
    void SetTextFont(const lv_font_t* font);
    // Called when the app closes: stops the timer.
    void OnHide();

    bool AlarmRinging() const { return ringing_; }
    bool NightLightOn() const { return night_on_; }
    // Seconds to the next ring (the alarm, or put off); 0 while it rings, -1
    // when none is due (off, or the clock is not known).
    int SecondsToNextRing() const;

private:
    enum class Page { kTimer, kAlarm, kNight };
    static constexpr int kNightColors = 4;
    static constexpr int kNightLengths = 3;

    std::function<void()> on_exit_;
    std::function<void()> wake_up_;
    std::function<void(bool, uint32_t)> set_night_light_;
    Countdown countdown_;
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* tabs_[3] = {};
    lv_obj_t* pages_[3] = {};
    Page page_ = Page::kTimer;

    // The timer page.
    lv_obj_t* time_label_ = nullptr;
    lv_obj_t* date_label_ = nullptr;
    lv_obj_t* timer_label_ = nullptr;
    lv_obj_t* start_icon_ = nullptr;
    lv_obj_t* presets_[4] = {};
    int rings_left_ = 0;  // Rings still to play once the timer ends
    int64_t next_ring_ms_ = 0;
    bool was_finished_ = false;

    // The alarm page, and the alarm ringing.
    Alarm alarm_;
    lv_obj_t* alarm_time_label_ = nullptr;
    lv_obj_t* alarm_switch_ = nullptr;
    lv_obj_t* every_day_button_ = nullptr;
    lv_obj_t* weekdays_button_ = nullptr;
    lv_obj_t* alarm_status_label_ = nullptr;
    int last_rung_minute_ = -1;  // Day and minute it last rang: once a minute
    bool ringing_ = false;
    int64_t ring_until_ms_ = 0;
    int64_t next_alarm_ring_ms_ = 0;
    int64_t snooze_until_ms_ = 0;     // Put off: rings again then
    int volume_before_ring_ = -1;     // Raised while it rings, if low
    lv_obj_t* ring_panel_ = nullptr;  // On the top layer, over every app
    lv_obj_t* ring_time_label_ = nullptr;
    const lv_font_t* text_font_ = nullptr;

    // The night light page.
    bool night_on_ = false;
    int night_color_ = 0;
    int night_length_ = 0;
    int64_t night_off_ms_ = 0;  // 0: all night
    lv_obj_t* night_button_ = nullptr;
    lv_obj_t* night_label_ = nullptr;
    lv_obj_t* color_buttons_[kNightColors] = {};
    lv_obj_t* length_buttons_[kNightLengths] = {};
    lv_obj_t* night_status_label_ = nullptr;

    lv_obj_t* MakePage();
    void BuildTimerPage(lv_obj_t* page);
    void BuildAlarmPage(lv_obj_t* page);
    void BuildNightPage(lv_obj_t* page);
    void ShowPage(Page page);

    void SelectPreset(int index);
    void ToggleStart();

    void SaveAlarm();
    void ShowAlarm();
    void StartRinging();
    // `snooze`: rings again in five minutes.
    void StopRinging(bool snooze);
    void BuildRingPanel();

    void SetNightLight(bool on);
    void ShowNightLight();

    void Tick();
    void TickTimer(int64_t now);
    void TickAlarm(int64_t now, const std::tm& local, bool clock_set);
};

}  // namespace apps
