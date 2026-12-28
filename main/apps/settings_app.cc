#include "settings_app.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

#include <esp_app_desc.h>
#include <esp_random.h>

#include "application.h"
#include "assets/lang_config.h"
#include "backlight.h"
#include "board.h"
#include "language.h"
#include "material_symbols.h"
#include "ui_helpers.h"

namespace apps {

namespace {

constexpr uint32_t kMutedText = 0xB0BEC5;
constexpr int kSleepMinutes[] = {0, 1, 2, 5, 10};  // 0: never
constexpr int kDeepMinutes[] = {0, 5, 15, 30, 60};  // Asleep this long; 0: never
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

SettingsApp::SettingsApp(std::function<void()> on_exit, PlayTime* play_time,
                         std::function<void()> on_play_time_changed)
    : on_exit_(std::move(on_exit)),
      play_time_(play_time),
      on_play_time_changed_(std::move(on_play_time_changed)) {
    screen_ = MakeScreen();
    lv_obj_t* bar = MakeTopBar(screen_, MATERIAL_SYMBOLS_HOME, [this]() { on_exit_(); });
    lv_obj_align(MakeText(bar, Tr("Cài đặt", "Settings")), LV_ALIGN_LEFT_MID, kTopBarTitleLeft, 0);

    // The settings in a column that scrolls under the top bar.
    lv_obj_t* list = lv_obj_create(screen_);
    list_ = list;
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
    lv_obj_t* card = MakeCard(list, Tr("Âm lượng", "Volume"), 92, &volume_value_);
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
    brightness_card_ =
        MakeCard(list, Tr("Độ sáng màn hình", "Screen brightness"), 92, &brightness_value_);
    brightness_slider_ = MakeSlider(
        brightness_card_, kMinBrightness, 100,
        [this](int step) {
            if (Backlight* backlight = Board::GetInstance().GetBacklight())
                SetBrightness(backlight->brightness() + step, true);
        },
        [this](int value) { SetBrightness(value, false); },
        [this](int value) { SetBrightness(value, true); });

    // Named in both languages, to be found by who reads only one.
    BuildRestartCard(
        list, language_, "Ngôn ngữ / Language", "Tiếng Việt", "English",
        [this]() { return !hooks_.english    ? -1
                          : hooks_.english() ? 1
                                             : 0; },
        [this](int i) { hooks_.set_english(i == 1); });

    // Sleeping by itself after a while with nothing going on.
    sleep_card_ =
        MakeMinutesCard(list, Tr("Tự ngủ khi không dùng", "Sleep when not used"), kSleepMinutes,
                        kSleepChoices, sleep_buttons_, [this](int minutes) {
                            if (hooks_.set_auto_sleep_minutes)
                                hooks_.set_auto_sleep_minutes(minutes);
                        });
    // Asleep for long: a deep sleep, which saves the battery.
    deep_card_ = MakeMinutesCard(list, Tr("Ngủ sâu (tiết kiệm pin) sau", "Deep sleep after"),
                                 kDeepMinutes, kDeepChoices, deep_buttons_, [this](int minutes) {
                                     if (hooks_.set_deep_sleep_minutes)
                                         hooks_.set_deep_sleep_minutes(minutes);
                                 });

    // The screen during stories.
    story_card_ =
        MakeCard(list, Tr("Tắt màn hình\nkhi kể chuyện", "Screen off\nduring stories"), 76);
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

    BuildRestartCard(
        list, turn_, Tr("Hướng màn hình", "Screen direction"), Tr("Ngang", "Landscape"),
        Tr("Dọc", "Portrait"),
        [this]() { return !hooks_.portrait    ? -1
                          : hooks_.portrait() ? 1
                                              : 0; },
        [this](int i) { hooks_.set_portrait(i == 1); });
    BuildPlayCard(list);

    // Sleep now and WiFi setup. Sleep shows only while charging; hidden, it
    // takes no room.
    actions_card_ = lv_obj_create(list);
    PlainBox(actions_card_);
    lv_obj_set_style_bg_opa(actions_card_, LV_OPA_TRANSP, 0);
    lv_obj_set_size(actions_card_, lv_pct(100), 56);
    lv_obj_set_flex_flow(actions_card_, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions_card_, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    sleep_now_button_ =
        MakeTextButton(actions_card_, Tr("Ngủ ngay", "Sleep now"), 136, 52, [this]() {
            if (hooks_.sleep_now)
                hooks_.sleep_now();
        });
    // Two taps, so a child does not restart it into WiFi setup by accident.
    wifi_button_ = MakeTextButton(actions_card_, Tr("Cài WiFi", "WiFi setup"), 136, 52, [this]() {
        if (!wifi_armed_) {
            wifi_armed_ = true;
            lv_label_set_text(wifi_label_, Tr("Chạm lần nữa", "Tap again"));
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

    BuildLock();
    UpdateVisibility();
}

void SettingsApp::BuildRestartCard(lv_obj_t* list, RestartChoice& choice, const char* title,
                                   const char* first, const char* second,
                                   std::function<int()> current, std::function<void(int)> pick) {
    choice.names[0] = first;
    choice.names[1] = second;
    choice.current = std::move(current);
    choice.pick = std::move(pick);
    choice.card = MakeCard(list, title, 96);
    lv_obj_t* row = lv_obj_create(choice.card);
    PlainBox(row);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_size(row, lv_pct(100), 44);
    lv_obj_align(row, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < 2; ++i) {
        // Two taps, as for WiFi: it restarts.
        choice.buttons[i] = MakeTextButton(row, "", 136, 42, [&choice, i]() {
            const int now = choice.current();
            if (now < 0 || now == i) {
                ShowRestartChoice(choice);
            } else if (!choice.armed) {
                choice.armed = true;
                lv_label_set_text(lv_obj_get_child(choice.buttons[i], 0),
                                  Tr("Chạm lần nữa", "Tap again"));
            } else {
                choice.armed = false;
                choice.pick(i);
            }
        });
    }
    ShowRestartChoice(choice);
}

void SettingsApp::ShowRestartChoice(RestartChoice& choice) {
    choice.armed = false;
    const int current = choice.current();
    for (int i = 0; i < 2; ++i) {
        lv_label_set_text(lv_obj_get_child(choice.buttons[i], 0), choice.names[i]);
        if (i == current)
            lv_obj_add_state(choice.buttons[i], LV_STATE_CHECKED);
        else
            lv_obj_remove_state(choice.buttons[i], LV_STATE_CHECKED);
    }
}

void SettingsApp::BuildPlayCard(lv_obj_t* list) {
    // Minutes a day in the apps for play, and fifteen more for today.
    lv_obj_t* card = MakeCard(list, Tr("Giờ chơi mỗi ngày", "Daily play time"), 140);
    lv_obj_t* row = lv_obj_create(card);
    PlainBox(row);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_size(row, lv_pct(100), 44);
    lv_obj_align(row, LV_ALIGN_TOP_MID, 0, 38);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < PlayTime::kChoiceCount; ++i) {
        const int minutes = PlayTime::kChoices[i];
        char text[12];
        if (minutes == 0)
            snprintf(text, sizeof(text), Tr("Tắt", "Off"));
        else
            snprintf(text, sizeof(text), Tr("%d ph", "%dm"), minutes);
        play_buttons_[i] = MakeTextButton(row, text, 52, 42, [this, minutes]() {
            play_time_->SetLimit(minutes);
            on_play_time_changed_();
            ShowPlayTime();
        });
    }
    play_left_label_ = MakeText(card, "", kMutedText);
    lv_obj_align(play_left_label_, LV_ALIGN_BOTTOM_LEFT, 14, -20);
    char extra[24];
    snprintf(extra, sizeof(extra), Tr("+%d ph", "+%d min"), PlayTime::kExtraMinutes);
    play_extra_button_ = MakeTextButton(card, extra, 84, 42, [this]() {
        play_time_->AddExtra();
        on_play_time_changed_();
        ShowPlayTime();
    });
    lv_obj_align(play_extra_button_, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
}

void SettingsApp::ShowPlayTime() {
    for (int i = 0; i < PlayTime::kChoiceCount; ++i) {
        if (PlayTime::kChoices[i] == play_time_->limit_minutes())
            lv_obj_add_state(play_buttons_[i], LV_STATE_CHECKED);
        else
            lv_obj_remove_state(play_buttons_[i], LV_STATE_CHECKED);
    }
    // Whole minutes, rounded up: "1 minute left" until the very end.
    const int left = play_time_->limited() ? (play_time_->LeftSeconds() + 59) / 60 : -1;
    if (left == shown_left_minutes_)
        return;
    shown_left_minutes_ = left;
    if (left < 0) {
        lv_label_set_text_fmt(play_left_label_, Tr("Đã chơi %d phút", "Played %d min"),
                              play_time_->used_seconds() / 60);
    } else if (left == 0) {
        lv_label_set_text(play_left_label_, Tr("Hết giờ hôm nay", "No time left today"));
    } else {
        lv_label_set_text_fmt(play_left_label_, Tr("Còn %d phút", "%d min left"), left);
    }
    if (play_time_->limited())
        lv_obj_remove_flag(play_extra_button_, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(play_extra_button_, LV_OBJ_FLAG_HIDDEN);
}

void SettingsApp::BuildLock() {
    // Over the settings, under the top bar: home still leaves.
    lock_ = lv_obj_create(screen_);
    PlainBox(lock_);
    lv_obj_set_style_bg_color(lock_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(lock_, LV_OPA_COVER, 0);
    lv_obj_set_pos(lock_, 0, kTopBar);
    lv_obj_set_size(lock_, lv_pct(100), LV_VER_RES - kTopBar);

    constexpr int kKeyW = 52, kKeyH = 40, kGap = 4;
    constexpr int kPadW = 3 * kKeyW + 2 * kGap;
    const int left_w = LV_HOR_RES - kPadW - 3 * 8;

    lv_obj_t* lock_icon = MakeIconLabel(lock_, MATERIAL_SYMBOLS_LOCK, kMutedText);
    lv_obj_align(lock_icon, LV_ALIGN_TOP_LEFT, 8, 6);
    lv_obj_t* title = MakeText(lock_, Tr("Phụ huynh", "Parents"), kMutedText);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 8, 42);
    question_label_ = MakeText(lock_, "");
    lv_obj_set_width(question_label_, left_w);
    lv_obj_align(question_label_, LV_ALIGN_TOP_LEFT, 8, 70);

    lv_obj_t* box = lv_obj_create(lock_);
    PlainBox(box);
    lv_obj_set_size(box, left_w, 40);
    lv_obj_set_style_radius(box, 10, 0);
    lv_obj_set_style_bg_color(box, lv_color_hex(kSurface), 0);
    lv_obj_align(box, LV_ALIGN_TOP_LEFT, 8, 100);
    answer_label_ = MakeText(box, "");
    lv_obj_center(answer_label_);

    hint_label_ = MakeText(lock_, "", 0xFF8A80);
    lv_obj_align(hint_label_, LV_ALIGN_TOP_LEFT, 8, 148);

    static const char* const kKeys[] = {"1", "2", "3", "4",   "5", "6",
                                        "7", "8", "9", "del", "0", "OK"};
    for (int i = 0; i < 12; ++i) {
        const char* key = kKeys[i];
        lv_obj_t* button = MakeTextButton(lock_, i == 9 ? Tr("Xoá", "Del") : key, kKeyW, kKeyH,
                                          [this, key]() { KeyPressed(key); });
        lv_obj_set_pos(button, LV_HOR_RES - 8 - kPadW + (i % 3) * (kKeyW + kGap),
                       4 + (i / 3) * (kKeyH + kGap));
        if (i == 11)
            lv_obj_set_style_bg_color(button, lv_color_hex(kAccent), 0);
    }
    lv_obj_add_flag(lock_, LV_OBJ_FLAG_HIDDEN);
}

void SettingsApp::NewPuzzle() {
    puzzle_ = MakePuzzle(esp_random());
    answer_.clear();
    wrong_ = 0;
    lv_label_set_text_fmt(question_label_, "%d x %d = ?", puzzle_.a, puzzle_.b);
    lv_label_set_text(answer_label_, "");
    lv_label_set_text(hint_label_, "");
}

void SettingsApp::KeyPressed(const char* key) {
    if (strcmp(key, "del") == 0) {
        if (!answer_.empty())
            answer_.pop_back();
    } else if (strcmp(key, "OK") == 0) {
        if (!answer_.empty() && atoi(answer_.c_str()) == puzzle_.answer()) {
            lv_obj_add_flag(lock_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(list_, LV_OBJ_FLAG_HIDDEN);
            return;
        }
        // Three wrong answers: another sum, so guessing does not get there.
        if (++wrong_ >= 3) {
            NewPuzzle();
        } else {
            answer_.clear();
        }
        lv_label_set_text(hint_label_, Tr("Chưa đúng", "Not right"));
    } else if (answer_.size() < 4) {
        answer_ += key;
    }
    lv_label_set_text(answer_label_, answer_.c_str());
}

void SettingsApp::OnShow() {
    shown_left_minutes_ = -2;
    if (play_time_->limited()) {
        NewPuzzle();
        lv_obj_remove_flag(lock_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(list_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(lock_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(list_, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_scroll_to_y(list_, 0, LV_ANIM_OFF);
    Refresh();
}

lv_obj_t* SettingsApp::MakeMinutesCard(lv_obj_t* list, const char* title, const int* minutes,
                                       int count, lv_obj_t** buttons,
                                       std::function<void(int)> on_pick) {
    lv_obj_t* card = MakeCard(list, title, 96);
    lv_obj_t* row = lv_obj_create(card);
    PlainBox(row);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_size(row, lv_pct(100), 44);
    lv_obj_align(row, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < count; ++i) {
        const int value = minutes[i];
        char text[12];
        if (value == 0)
            snprintf(text, sizeof(text), Tr("Tắt", "Off"));
        else
            snprintf(text, sizeof(text), Tr("%d ph", "%dm"), value);
        buttons[i] = MakeTextButton(row, text, 52, 42, [this, value, on_pick]() {
            on_pick(value);
            ShowSleepChoice();
        });
    }
    return card;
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
    ShowRestartChoice(turn_);
    ShowRestartChoice(language_);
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
    show(deep_card_, hooks_.deep_sleep_minutes && hooks_.set_deep_sleep_minutes);
    show(story_card_, hooks_.story_screen_off && hooks_.set_story_screen_off);
    show(turn_.card, hooks_.portrait && hooks_.set_portrait);
    show(language_.card, hooks_.english && hooks_.set_english);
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
    const auto show = [](lv_obj_t** buttons, const int* choices, int count, int minutes) {
        for (int i = 0; i < count; ++i) {
            if (choices[i] == minutes)
                lv_obj_add_state(buttons[i], LV_STATE_CHECKED);
            else
                lv_obj_remove_state(buttons[i], LV_STATE_CHECKED);
        }
    };
    show(sleep_buttons_, kSleepMinutes, kSleepChoices,
         hooks_.auto_sleep_minutes ? hooks_.auto_sleep_minutes() : -1);
    show(deep_buttons_, kDeepMinutes, kDeepChoices,
         hooks_.deep_sleep_minutes ? hooks_.deep_sleep_minutes() : -1);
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
    ShowPlayTime();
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
        snprintf(info, sizeof(info), Tr("Pin %d%%%s - phiên bản %s", "Battery %d%%%s - version %s"),
                 level, charging ? Tr(", đang sạc", ", charging") : "", app->version);
    } else {
        snprintf(info, sizeof(info), Tr("Phiên bản %s", "Version %s"), app->version);
    }
    if (shown_ != info) {
        shown_ = info;
        lv_label_set_text(info_label_, info);
    }
}

void SettingsApp::OnHide() {
    wifi_armed_ = false;
    lv_label_set_text(wifi_label_, Tr("Cài WiFi", "WiFi setup"));
    lv_obj_remove_state(wifi_button_, LV_STATE_CHECKED);
    ShowRestartChoice(turn_);
    ShowRestartChoice(language_);
}

}  // namespace apps
