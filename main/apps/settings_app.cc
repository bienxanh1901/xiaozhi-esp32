#include "settings_app.h"

#include <algorithm>
#include <cstdio>
#include <utility>

#include <esp_app_desc.h>

#include "application.h"
#include "assets/lang_config.h"
#include "backlight.h"
#include "board.h"
#include "material_symbols.h"
#include "ui_helpers.h"

namespace apps {

namespace {

constexpr uint32_t kMutedText = 0xB0BEC5;
constexpr int kSleepMinutes[] = {0, 1, 2, 5, 10};  // 0: never
constexpr int kMinBrightness = 10;                 // Never dark by mistake

lv_obj_t* MakeText(lv_obj_t* parent, const char* text, uint32_t color = 0xFFFFFF) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

lv_obj_t* MakeTextButton(lv_obj_t* parent, const char* text, int w, int h,
                         std::function<void()> on_click) {
    lv_obj_t* button = lv_button_create(parent);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_pad_all(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x37474F), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kAccent), LV_STATE_CHECKED);
    lv_obj_t* label = MakeText(button, text);
    lv_obj_center(label);
    BindClick(button, std::move(on_click));
    return button;
}

void PlayBeep() {
    // Lets a child hear how loud it is now. From the main task: the sound
    // queue may block. Not during a conversation.
    auto& app = Application::GetInstance();
    app.Schedule([&app]() {
        if (app.GetDeviceState() == kDeviceStateIdle)
            app.PlaySound(Lang::Sounds::OGG_POPUP);
    });
}

}  // namespace

SettingsApp::SettingsApp(std::function<void()> on_exit) : on_exit_(std::move(on_exit)) {
    screen_ = MakeScreen();
    lv_obj_t* bar = MakeTopBar(screen_, MATERIAL_SYMBOLS_HOME, [this]() { on_exit_(); });
    lv_obj_align(MakeText(bar, "Cài đặt"), LV_ALIGN_LEFT_MID, kTopBarTitleLeft, 0);

    // The settings in a column that scrolls under the top bar.
    lv_obj_t* list = lv_obj_create(screen_);
    PlainBox(list);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_all(list, 8, 0);
    lv_obj_set_style_pad_row(list, 8, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_pos(list, 0, kTopBar);
    lv_obj_set_size(list, lv_pct(100), LV_VER_RES - kTopBar);

    // Volume: drag the slider, or step with the buttons. While dragging only
    // the number follows (each set is saved to flash); one beep at the end.
    lv_obj_t* card = MakeCard(list, "Âm lượng", 92, &volume_value_);
    volume_slider_ = MakeSlider(
        card, 0, 100,
        [this](int step) {
            SetVolume(Board::GetInstance().GetAudioCodec()->output_volume() + step);
            PlayBeep();
        },
        [this](int value) { lv_label_set_text_fmt(volume_value_, "%d%%", value); },
        [this](int value) {
            SetVolume(value);
            PlayBeep();
        });

    // Brightness: follows the finger, saved when it lifts.
    brightness_card_ = MakeCard(list, "Độ sáng màn hình", 92, &brightness_value_);
    brightness_slider_ = MakeSlider(
        brightness_card_, kMinBrightness, 100,
        [this](int step) {
            if (Backlight* backlight = Board::GetInstance().GetBacklight())
                SetBrightness(backlight->brightness() + step, true);
        },
        [this](int value) { SetBrightness(value, false); },
        [this](int value) { SetBrightness(value, true); });

    // Sleeping by itself after a while with nothing going on.
    sleep_card_ = MakeCard(list, "Tự ngủ khi không dùng", 96);
    lv_obj_t* row = lv_obj_create(sleep_card_);
    PlainBox(row);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_size(row, lv_pct(100), 44);
    lv_obj_align(row, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < kSleepChoices; ++i) {
        char text[12];
        if (kSleepMinutes[i] == 0)
            snprintf(text, sizeof(text), "Tắt");
        else
            snprintf(text, sizeof(text), "%d ph", kSleepMinutes[i]);
        sleep_buttons_[i] = MakeTextButton(row, text, 52, 42, [this, i]() {
            if (hooks_.set_auto_sleep_minutes)
                hooks_.set_auto_sleep_minutes(kSleepMinutes[i]);
            ShowSleepChoice();
        });
    }

    // The screen during stories.
    story_card_ = MakeCard(list, "Tắt màn hình\nkhi kể chuyện", 64);
    story_switch_ = lv_switch_create(story_card_);
    lv_obj_set_size(story_switch_, 64, 34);
    lv_obj_align(story_switch_, LV_ALIGN_RIGHT_MID, -14, 0);
    lv_obj_set_ext_click_area(story_switch_, 12);
    lv_obj_set_style_bg_color(
        story_switch_, lv_color_hex(kAccent),
        static_cast<lv_style_selector_t>(LV_PART_INDICATOR) | LV_STATE_CHECKED);
    BindEvent(story_switch_, LV_EVENT_VALUE_CHANGED, [this]() {
        if (hooks_.set_story_screen_off)
            hooks_.set_story_screen_off(lv_obj_has_state(story_switch_, LV_STATE_CHECKED));
    });

    // Sleep now and WiFi setup. Sleep shows only while charging; hidden, it
    // takes no room.
    actions_card_ = lv_obj_create(list);
    PlainBox(actions_card_);
    lv_obj_set_style_bg_opa(actions_card_, LV_OPA_TRANSP, 0);
    lv_obj_set_size(actions_card_, lv_pct(100), 56);
    lv_obj_set_flex_flow(actions_card_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions_card_, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    sleep_now_button_ = MakeTextButton(actions_card_, "Ngủ ngay", 136, 52, [this]() {
        if (hooks_.sleep_now)
            hooks_.sleep_now();
    });
    // Two taps, so a child does not restart it into WiFi setup by accident.
    wifi_button_ = MakeTextButton(actions_card_, "Cài WiFi", 136, 52, [this]() {
        if (!wifi_armed_) {
            wifi_armed_ = true;
            lv_label_set_text(wifi_label_, "Chạm lần nữa");
            lv_obj_add_state(wifi_button_, LV_STATE_CHECKED);
            return;
        }
        wifi_armed_ = false;
        if (hooks_.wifi_setup)
            hooks_.wifi_setup();
    });
    wifi_label_ = lv_obj_get_child(wifi_button_, 0);

    // The battery and the firmware version.
    info_label_ = MakeText(list, "", kMutedText);
    lv_obj_set_width(info_label_, lv_pct(100));
    lv_label_set_long_mode(info_label_, LV_LABEL_LONG_MODE_WRAP);

    UpdateVisibility();
}

lv_obj_t* SettingsApp::MakeCard(lv_obj_t* list, const char* title, int height, lv_obj_t** value) {
    lv_obj_t* card = lv_obj_create(list);
    PlainBox(card);
    lv_obj_set_size(card, lv_pct(100), height);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, lv_color_hex(kSurface), 0);
    // A swipe on a card scrolls the list.
    lv_obj_add_flag(card, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_align(MakeText(card, title), LV_ALIGN_TOP_LEFT, 14, 10);
    if (value != nullptr) {
        *value = MakeText(card, "");
        lv_obj_align(*value, LV_ALIGN_TOP_RIGHT, -14, 10);
    }
    return card;
}

lv_obj_t* SettingsApp::MakeSlider(lv_obj_t* card, int min, int max,
                                  std::function<void(int)> on_step,
                                  std::function<void(int)> on_drag,
                                  std::function<void(int)> on_release) {
    // [-] slider [+]
    lv_obj_t* minus = MakeIconButton(card, MATERIAL_SYMBOLS_KEYBOARD_ARROW_LEFT, 48, 44,
                                     [on_step]() { on_step(-10); });
    lv_obj_align(minus, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    lv_obj_t* plus = MakeIconButton(card, MATERIAL_SYMBOLS_KEYBOARD_ARROW_RIGHT, 48, 44,
                                    [on_step]() { on_step(10); });
    lv_obj_align(plus, LV_ALIGN_BOTTOM_RIGHT, -8, -8);

    lv_obj_t* slider = lv_slider_create(card);
    lv_slider_set_range(slider, min, max);
    lv_obj_set_size(slider, LV_HOR_RES - 16 - 2 * (8 + 48) - 2 * 22, 16);
    lv_obj_align(slider, LV_ALIGN_BOTTOM_MID, 0, -22);
    lv_obj_set_ext_click_area(slider, 16);
    lv_obj_set_style_bg_color(slider, lv_color_hex(kAccent), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(slider, lv_color_white(), LV_PART_KNOB);
    // Dragging the knob must not scroll the list.
    lv_obj_remove_flag(slider, LV_OBJ_FLAG_SCROLL_CHAIN);
    BindEvent(slider, LV_EVENT_VALUE_CHANGED,
              [slider, on_drag]() { on_drag(static_cast<int>(lv_slider_get_value(slider))); });
    BindEvent(slider, LV_EVENT_RELEASED, [slider, on_release]() {
        on_release(static_cast<int>(lv_slider_get_value(slider)));
    });
    return slider;
}

void SettingsApp::SetHooks(SettingsHooks hooks) {
    hooks_ = std::move(hooks);
    UpdateVisibility();
    Refresh();
}

void SettingsApp::SetCharging(bool charging) {
    charging_ = charging;
    UpdateVisibility();
}

void SettingsApp::UpdateVisibility() {
    const auto show = [](lv_obj_t* obj, bool visible) {
        if (visible)
            lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
        else
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    };
    show(brightness_card_, Board::GetInstance().GetBacklight() != nullptr);
    show(sleep_card_, hooks_.auto_sleep_minutes && hooks_.set_auto_sleep_minutes);
    show(story_card_, hooks_.story_screen_off && hooks_.set_story_screen_off);
    show(sleep_now_button_, hooks_.sleep_now && charging_);
    show(wifi_button_, static_cast<bool>(hooks_.wifi_setup));
    show(actions_card_, (hooks_.sleep_now && charging_) || hooks_.wifi_setup);
}

void SettingsApp::SetVolume(int volume) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    volume = std::clamp(volume, 0, 100);
    volume = (volume + 2) / 5 * 5;  // Whole steps of five
    if (volume != codec->output_volume())
        codec->SetOutputVolume(volume);  // Saved, so it is kept after a restart
    Refresh();
}

void SettingsApp::SetBrightness(int brightness, bool save) {
    Backlight* backlight = Board::GetInstance().GetBacklight();
    if (backlight == nullptr)
        return;
    brightness = std::clamp(brightness, kMinBrightness, 100);
    if (save)
        brightness = (brightness + 2) / 5 * 5;
    backlight->SetBrightness(static_cast<uint8_t>(brightness), save);
    lv_label_set_text_fmt(brightness_value_, "%d%%", brightness);
    if (!lv_obj_has_state(brightness_slider_, LV_STATE_PRESSED))
        lv_slider_set_value(brightness_slider_, brightness, LV_ANIM_OFF);
}

void SettingsApp::ShowSleepChoice() {
    const int minutes = hooks_.auto_sleep_minutes ? hooks_.auto_sleep_minutes() : -1;
    for (int i = 0; i < kSleepChoices; ++i) {
        if (kSleepMinutes[i] == minutes)
            lv_obj_add_state(sleep_buttons_[i], LV_STATE_CHECKED);
        else
            lv_obj_remove_state(sleep_buttons_[i], LV_STATE_CHECKED);
    }
}

void SettingsApp::Refresh() {
    auto& board = Board::GetInstance();
    // Labels are only set on a change: each set redraws.
    const int volume = board.GetAudioCodec()->output_volume();
    if (!lv_obj_has_state(volume_slider_, LV_STATE_PRESSED) &&
        (volume != lv_slider_get_value(volume_slider_) || shown_.empty())) {
        lv_label_set_text_fmt(volume_value_, "%d%%", volume);
        lv_slider_set_value(volume_slider_, volume, LV_ANIM_OFF);
    }
    Backlight* backlight = board.GetBacklight();
    if (backlight != nullptr && !lv_obj_has_state(brightness_slider_, LV_STATE_PRESSED)) {
        // Dark while asleep or during a story: show the level it comes back to.
        const int brightness = backlight->brightness();
        if (brightness > 0 &&
            (brightness != lv_slider_get_value(brightness_slider_) || shown_.empty())) {
            lv_label_set_text_fmt(brightness_value_, "%d%%", brightness);
            lv_slider_set_value(brightness_slider_, brightness, LV_ANIM_OFF);
        }
    }
    ShowSleepChoice();
    if (hooks_.story_screen_off) {
        if (hooks_.story_screen_off())
            lv_obj_add_state(story_switch_, LV_STATE_CHECKED);
        else
            lv_obj_remove_state(story_switch_, LV_STATE_CHECKED);
    }

    int level = 0;
    bool charging = false, discharging = false;
    const esp_app_desc_t* app = esp_app_get_description();
    char info[96];
    if (board.GetBatteryLevel(level, charging, discharging)) {
        snprintf(info, sizeof(info), "Pin %d%%%s - phiên bản %s", level,
                 charging ? ", đang sạc" : "", app->version);
    } else {
        snprintf(info, sizeof(info), "Phiên bản %s", app->version);
    }
    if (shown_ != info) {
        shown_ = info;
        lv_label_set_text(info_label_, info);
    }
}

void SettingsApp::OnHide() {
    wifi_armed_ = false;
    lv_label_set_text(wifi_label_, "Cài WiFi");
    lv_obj_remove_state(wifi_button_, LV_STATE_CHECKED);
}

}  // namespace apps
