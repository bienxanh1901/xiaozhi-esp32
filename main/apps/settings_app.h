#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include <lvgl.h>

#include "play_time.h"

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
    // Minutes asleep before the board powers down into a deep sleep (woken by
    // a touch, BOOT or the alarm); 0 is never.
    std::function<int()> deep_sleep_minutes;
    std::function<void(int)> set_deep_sleep_minutes;
    // Whether the screen goes dark while a story plays.
    std::function<bool()> story_screen_off;
    std::function<void(bool)> set_story_screen_off;
    // Whether the screen is upright. Changing it restarts the device.
    std::function<bool()> portrait;
    std::function<void(bool)> set_portrait;
    // Whether the texts are in English, else Vietnamese. Changing it restarts
    // the device.
    std::function<bool()> english;
    std::function<void(bool)> set_english;
    // Opens WiFi configuration (the device restarts into it).
    std::function<void()> wifi_setup;

    // Not settings, but the board too: the Clock app's alarm lights the
    // screen if the board sleeps, and its night light uses the board's light.
    std::function<void()> wake_up;
    // `rgb` as 0xRRGGBB; ignored when off.
    std::function<void(bool on, uint32_t rgb)> set_night_light;
};

/**
 * The Settings app: every setting in one place. The speaker volume and the
 * screen brightness (both saved), sleeping by itself after a while, the screen
 * during stories, which way up the screen is, the language, the daily play time, sleep now, WiFi
 * setup, and the battery and firmware version. While the play time is limited, a sum for grown-ups
 * must be solved before the settings show. Everything runs in the LVGL context.
 */
class SettingsApp {
public:
    // `play_time` is the launcher's; `on_play_time_changed` saves it.
    SettingsApp(std::function<void()> on_exit, PlayTime* play_time,
                std::function<void()> on_play_time_changed);

    lv_obj_t* screen() const { return screen_; }
    void SetHooks(SettingsHooks hooks);
    void SetCharging(bool charging);
    // Called when the app opens, and then on the launcher's tick: the chatbot
    // can change the volume too ("nói to lên").
    void Refresh();
    // Called when the app opens: locked while the play time is limited.
    void OnShow();
    void OnHide();

private:
    std::function<void()> on_exit_;
    PlayTime* play_time_;
    std::function<void()> on_play_time_changed_;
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
    lv_obj_t* deep_card_ = nullptr;
    static constexpr int kDeepChoices = 5;
    lv_obj_t* deep_buttons_[kDeepChoices] = {};
    lv_obj_t* story_card_ = nullptr;
    lv_obj_t* story_switch_ = nullptr;
    // One of two, which restarts the device when changed.
    struct RestartChoice {
        lv_obj_t* card = nullptr;
        lv_obj_t* buttons[2] = {};
        const char* names[2] = {};
        bool armed = false;            // Tapped once: the next tap changes it
        std::function<int()> current;  // -1: not known
        std::function<void(int)> pick;
    };
    RestartChoice language_;  // Vietnamese, English
    RestartChoice turn_;      // Landscape, portrait
    lv_obj_t* play_buttons_[PlayTime::kChoiceCount] = {};
    lv_obj_t* play_left_label_ = nullptr;
    lv_obj_t* play_extra_button_ = nullptr;
    int shown_left_minutes_ = -2;  // What the label shows; -1 is no limit
    lv_obj_t* actions_card_ = nullptr;
    lv_obj_t* sleep_now_button_ = nullptr;
    lv_obj_t* wifi_button_ = nullptr;
    lv_obj_t* wifi_label_ = nullptr;
    bool wifi_armed_ = false;  // Tapped once: the next tap opens WiFi setup
    lv_obj_t* info_label_ = nullptr;
    std::string shown_;  // The info line shown; empty until the first refresh

    // The lock: a sum and a keypad over the settings.
    lv_obj_t* list_ = nullptr;
    lv_obj_t* lock_ = nullptr;
    lv_obj_t* question_label_ = nullptr;
    lv_obj_t* answer_label_ = nullptr;
    lv_obj_t* hint_label_ = nullptr;
    Puzzle puzzle_;
    std::string answer_;
    int wrong_ = 0;

    lv_obj_t* MakeCard(lv_obj_t* list, const char* title, int height, lv_obj_t** value = nullptr);
    lv_obj_t* MakeSlider(lv_obj_t* card, int min, int max, std::function<void(int)> on_step,
                         std::function<void(int)> on_drag, std::function<void(int)> on_release);
    void SetVolume(int volume);
    void SetBrightness(int brightness, bool save);
    void ShowSleepChoice();
    // A card with a row of buttons, one per number of minutes (0: "Tắt").
    lv_obj_t* MakeMinutesCard(lv_obj_t* list, const char* title, const int* minutes, int count,
                              lv_obj_t** buttons, std::function<void(int)> on_pick);
    void BuildRestartCard(lv_obj_t* list, RestartChoice& choice, const char* title,
                          const char* first, const char* second, std::function<int()> current,
                          std::function<void(int)> pick);
    static void ShowRestartChoice(RestartChoice& choice);
    void BuildPlayCard(lv_obj_t* list);
    void ShowPlayTime();
    void BuildLock();
    void NewPuzzle();
    void KeyPressed(const char* key);
    void UpdateVisibility();
};

}  // namespace apps
