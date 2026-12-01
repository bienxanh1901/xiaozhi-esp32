#pragma once

#include <functional>

#include <lvgl.h>

#include "app_logic.h"

namespace apps {

/**
 * The Clock app: the time and date (from the server's clock, once set) and a
 * countdown timer with 1, 3, 5 and 10 minute presets that rings when it ends.
 * Everything runs in the LVGL context.
 */
class ClockApp {
public:
    explicit ClockApp(std::function<void()> on_exit);

    lv_obj_t* screen() const { return screen_; }
    // Called when the app closes: stops the timer.
    void OnHide();

private:
    std::function<void()> on_exit_;
    Countdown countdown_;
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* time_label_ = nullptr;
    lv_obj_t* date_label_ = nullptr;
    lv_obj_t* timer_label_ = nullptr;
    lv_obj_t* start_icon_ = nullptr;
    lv_obj_t* presets_[4] = {};
    int rings_left_ = 0;  // Rings still to play once the timer ends
    int64_t next_ring_ms_ = 0;
    bool was_finished_ = false;

    void SelectPreset(int index);
    void ToggleStart();
    void Tick();
};

}  // namespace apps
