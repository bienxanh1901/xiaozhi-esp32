#pragma once

#include <functional>
#include <string>

#include <lvgl.h>

namespace apps {

// What the board lets the Settings app change. Any of them may be left empty:
// the app then hides that setting.
struct SettingsHooks {
    // Screen off, chatbot off, until a touch or BOOT. Offered only while
    // charging (SettingsApp::SetCharging).
    std::function<void()> sleep_now;
    // Minutes with nothing going on before the board sleeps by itself; 0 is never.
    std::function<int()> auto_sleep_minutes;
    std::function<void(int)> set_auto_sleep_minutes;
    // Whether the screen goes dark while a story plays.
    std::function<bool()> story_screen_off;
    std::function<void(bool)> set_story_screen_off;
    // Opens WiFi configuration (the device restarts into it).
    std::function<void()> wifi_setup;
};

/**
 * The Settings app: every setting in one place. The speaker volume and the
 * screen brightness (both saved), sleeping by itself after a while, the screen
 * during stories, sleep now, WiFi setup, and the battery and firmware version.
 * Everything runs in the LVGL context.
 */
class SettingsApp {
public:
    explicit SettingsApp(std::function<void()> on_exit);

    lv_obj_t* screen() const { return screen_; }
    void SetHooks(SettingsHooks hooks);
    void SetCharging(bool charging);
    // Called when the app opens, and then on the launcher's tick: the chatbot
    // can change the volume too ("nói to lên").
    void Refresh();
    void OnHide();

private:
    std::function<void()> on_exit_;
    SettingsHooks hooks_;
    bool charging_ = false;
    lv_obj_t* screen_ = nullptr;

    lv_obj_t* volume_slider_ = nullptr;
    lv_obj_t* volume_value_ = nullptr;
    lv_obj_t* brightness_card_ = nullptr;
    lv_obj_t* brightness_slider_ = nullptr;
    lv_obj_t* brightness_value_ = nullptr;
    lv_obj_t* sleep_card_ = nullptr;
    static constexpr int kSleepChoices = 5;
    lv_obj_t* sleep_buttons_[kSleepChoices] = {};
    lv_obj_t* story_card_ = nullptr;
    lv_obj_t* story_switch_ = nullptr;
    lv_obj_t* actions_card_ = nullptr;
    lv_obj_t* sleep_now_button_ = nullptr;
    lv_obj_t* wifi_button_ = nullptr;
    lv_obj_t* wifi_label_ = nullptr;
    bool wifi_armed_ = false;  // Tapped once: the next tap opens WiFi setup
    lv_obj_t* info_label_ = nullptr;
    std::string shown_;  // The info line shown; empty until the first refresh

    lv_obj_t* MakeCard(lv_obj_t* list, const char* title, int height, lv_obj_t** value = nullptr);
    lv_obj_t* MakeSlider(lv_obj_t* card, int min, int max, std::function<void(int)> on_step,
                         std::function<void(int)> on_drag, std::function<void(int)> on_release);
    void SetVolume(int volume);
    void SetBrightness(int brightness, bool save);
    void ShowSleepChoice();
    void UpdateVisibility();
};

}  // namespace apps
