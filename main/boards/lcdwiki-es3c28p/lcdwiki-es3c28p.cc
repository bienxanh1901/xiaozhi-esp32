#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <esp_lcd_panel_vendor.h>
#include <atomic>

#include <wifi_station.h>
#include "application.h"
#include "apps/launcher.h"
#include "battery_gauge.h"
#include "button.h"
#include "codecs/es8311_audio_codec.h"
#include "config.h"
#include "display/eye_display.h"
#include "display/lcd_display.h"
#include "mcp_server.h"
#include "music/local_player.h"
#include "settings.h"
#include "wifi_board.h"

#include <driver/i2c_master.h>
#include <driver/rtc_io.h>
#include <driver/sdmmc_host.h>
#include <driver/spi_common.h>
#include <esp_log.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <esp_vfs_fat.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdmmc_cmd.h>

#include "led/single_led.h"
#include "system_reset.h"
#include "esp_lcd_ili9341.h"
#include "material_symbols.h"

LV_FONT_DECLARE(font_material_symbols_30_4);
LV_FONT_DECLARE(BUILTIN_ICON_FONT);
LV_FONT_DECLARE(BUILTIN_TEXT_FONT);

#define TAG "LcdwikiEs3c28p"

class TouchDriver {
public:
    TouchDriver() : dev_(nullptr) {}

    bool Init(i2c_master_bus_handle_t bus, uint8_t addr) {
        i2c_device_config_t cfg = {
            .device_address = addr,
            .scl_speed_hz = 400000,
            .scl_wait_us = 0,
        };
        return i2c_master_bus_add_device(bus, &cfg, &dev_) == ESP_OK;
    }

    bool Read(bool &touched, uint16_t &x, uint16_t &y) {
        touched = false;
        x = y = 0;
        if (!dev_) return false;

        uint8_t reg = 0x02;
        uint8_t buf[5];
        if (i2c_master_transmit_receive(dev_, &reg, 1, buf, sizeof(buf), 50) != ESP_OK)
            return false;

        uint8_t points = buf[0] & 0x0F;
        if (points == 0) return true;

        const uint16_t px = ((buf[1] & 0x0F) << 8) | buf[2];
        const uint16_t py = ((buf[3] & 0x0F) << 8) | buf[4];
        // A noisy reading (seen while charging): more points than the panel
        // tracks, or a point off the panel. Treat it as no touch.
        if (points > 2 || px >= kRawWidth || py >= kRawHeight)
            return true;

        touched = true;
        x = px;
        y = py;
        return true;
    }

private:
    // The panel's own (portrait) size.
    static constexpr uint16_t kRawWidth = TOUCH_SWAP_XY ? DISPLAY_HEIGHT : DISPLAY_WIDTH;
    static constexpr uint16_t kRawHeight = TOUCH_SWAP_XY ? DISPLAY_WIDTH : DISPLAY_HEIGHT;

    i2c_master_dev_handle_t dev_;
};

// The RGB light shows the chatbot's state. While the chatbot is idle it can be
// the Clock app's night light instead, dimmed to a soft glow.
class NightLightLed : public SingleLed {
public:
    explicit NightLightLed(gpio_num_t gpio) : SingleLed(gpio) {}

    // From the main task, like the state changes.
    void SetNightLight(bool on, uint32_t rgb) {
        night_on_ = on;
        rgb_ = rgb;
        OnStateChanged();
    }

    void OnStateChanged() override {
        if (night_on_ && Application::GetInstance().GetDeviceState() == kDeviceStateIdle) {
            const auto dim = [](uint32_t value) {
                return static_cast<uint8_t>((value & 0xFF) * kLevel / 255);
            };
            SetColor(dim(rgb_ >> 16), dim(rgb_ >> 8), dim(rgb_));
            TurnOn();
            return;
        }
        SingleLed::OnStateChanged();
    }

private:
    static constexpr uint32_t kLevel = 40;  // Of 255: the states use 2 to 16
    bool night_on_ = false;
    uint32_t rgb_ = 0;
};

class LcdwikiEs3c28pBoard : public WifiBoard {
private:
    Button boot_button_;
    EyeDisplay *display_;
    i2c_master_bus_handle_t codec_i2c_bus_;
    TouchDriver touch_;
    BatteryGauge* battery_gauge_ = nullptr;
    int battery_ticks_ = 0;
    lv_obj_t* talk_button_ = nullptr;
    lv_obj_t* talk_icon_ = nullptr;
    lv_indev_t* touch_indev_ = nullptr;
    bool touch_down_ = false;
    int64_t touch_down_ms_ = 0;
    // The panel drops a held finger for up to ~150 ms at a time; a gap that
    // short keeps the touch pressed at its last point instead of a release.
    static constexpr int64_t kReleaseHoldMs = 160;
    int64_t last_touch_ms_ = 0;
    int last_sx_ = 0;
    int last_sy_ = 0;
    bool sd_mounted_ = false;
    LocalMusicPlayer* music_player_ = nullptr;
    Launcher* launcher_ = nullptr;
    lv_obj_t* boot_cover_ = nullptr;  // Black until the launcher is up
    DeviceState talk_button_state_ = kDeviceStateUnknown;
    lv_obj_t* battery_icon_ = nullptr;
    lv_obj_t* battery_text_ = nullptr;
    esp_timer_handle_t battery_timer_ = nullptr;
    int logged_level_ = -1;
    bool logged_charging_ = false;
    // Sleep (Settings' button while charging, or by itself): screen off,
    // chatbot and wake word off, until a touch or BOOT.
    std::atomic<bool> sleeping_{false};
    bool swallow_touch_ = false;  // The touch that wakes it does nothing else
    lv_obj_t* sleep_cover_ = nullptr;
    uint8_t brightness_before_sleep_ = 100;
    bool chat_suspended_before_sleep_ = false;  // Music, Games and Piano suspend it

    // Asleep by itself after a few minutes (Settings, 2 by default, 0 never)
    // with nothing going on: no touch or BOOT, the chatbot idle, no song or
    // story playing, not on the clock (unless the night light is on) and no
    // alarm ringing. Saved in NVS "power".
    std::atomic<int> auto_sleep_minutes_{2};
    std::atomic<int64_t> last_activity_ms_{0};

    // Asleep this long (Settings, 15 minutes by default, 0 never) and not
    // charging: the chip powers down into a deep sleep, which a touch, BOOT
    // or the coming alarm wakes. Waking restarts the firmware. Not with the
    // night light on, nor with the alarm close. Saved in NVS "power".
    std::atomic<int> deep_sleep_minutes_{15};
    int64_t sleep_started_ms_ = 0;
    esp_lcd_panel_handle_t panel_ = nullptr;
    bool woke_for_alarm_ = false;  // Out of a deep sleep for the alarm: stays dark

    // While a story plays the screen goes dark once nobody has touched it for
    // a while; a touch or BOOT lights it again and the story plays on. On by
    // default; Settings turns it off.
    static constexpr int64_t kStoryScreenOffMs = 15000;
    std::atomic<bool> story_screen_off_{true};
    std::atomic<bool> story_dark_{false};
    bool story_was_playing_ = false;
    int64_t story_lit_ms_ = 0;  // When the story started or the screen was last lit
    lv_obj_t* story_cover_ = nullptr;
    uint8_t brightness_before_story_ = 100;

    // Black, and over everything, so nothing is touched by accident. Call with
    // the display lock held.
    static lv_obj_t* MakeBlackCover() {
        lv_obj_t* cover = lv_obj_create(lv_layer_sys());
        lv_obj_remove_style_all(cover);
        lv_obj_set_size(cover, LV_PCT(100), LV_PCT(100));
        lv_obj_set_style_bg_color(cover, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
        return cover;
    }

    // Call with the display lock held.
    void DarkenStoryScreen() {
        if (story_dark_)
            return;
        ESP_LOGI(TAG, "Story playing, screen off");
        brightness_before_story_ = GetBacklight()->brightness();
        story_cover_ = MakeBlackCover();
        GetBacklight()->SetBrightness(0);
        story_dark_ = true;
    }

    // Call with the display lock held.
    void LightStoryScreen() {
        story_lit_ms_ = esp_timer_get_time() / 1000;
        if (!story_dark_)
            return;
        ESP_LOGI(TAG, "Screen on");
        story_dark_ = false;
        if (story_cover_ != nullptr) {
            lv_obj_delete(story_cover_);
            story_cover_ = nullptr;
        }
        GetBacklight()->SetBrightness(brightness_before_story_ > 0 ? brightness_before_story_
                                                                   : 100);
    }

    // From the LVGL task, which holds the lock.
    void UpdateStoryScreen() {
        const int64_t now_ms = esp_timer_get_time() / 1000;
        const bool story = !sleeping_ && story_screen_off_ &&
                           (Application::GetInstance().IsStoryPlaying() ||
                            (launcher_ != nullptr && launcher_->IsTellingStories()));
        if (story != story_was_playing_) {
            story_was_playing_ = story;
            story_lit_ms_ = now_ms;
        }
        if (!story) {
            LightStoryScreen();  // The story ended or was stopped
            return;
        }
        if (touch_down_)
            story_lit_ms_ = now_ms;
        if (now_ms - story_lit_ms_ >= kStoryScreenOffMs)
            DarkenStoryScreen();
    }

    void NoteActivity() { last_activity_ms_ = esp_timer_get_time() / 1000; }

    // From the LVGL task, which holds the lock.
    void UpdateAutoSleep() {
        if (sleeping_)
            return;
        auto& app = Application::GetInstance();
        const bool busy = touch_down_ || app.GetDeviceState() != kDeviceStateIdle ||
                          (music_player_ != nullptr &&
                           music_player_->GetState() == LocalMusicPlayer::State::kPlaying) ||
                          (launcher_ != nullptr && launcher_->KeepsScreenOn());
        const int64_t now_ms = esp_timer_get_time() / 1000;
        const int minutes = auto_sleep_minutes_;
        if (busy || last_activity_ms_ == 0 || minutes <= 0) {
            last_activity_ms_ = now_ms;
            return;
        }
        if (now_ms - last_activity_ms_ >= int64_t{minutes} * 60 * 1000) {
            ESP_LOGI(TAG, "Nothing going on for %d min", minutes);
            EnterSleep();
        }
    }

    // Call with the display lock held.
    void EnterSleep() {
        if (sleeping_)
            return;
        ESP_LOGI(TAG, "Sleeping");
        brightness_before_sleep_ = GetBacklight()->brightness();
        chat_suspended_before_sleep_ = Application::GetInstance().IsChatSuspended();
        sleep_cover_ = MakeBlackCover();
        GetBacklight()->SetBrightness(0);
        sleeping_ = true;
        sleep_started_ms_ = esp_timer_get_time() / 1000;
        // Ends any conversation and turns the wake word off; the microphone
        // then powers down on its own.
        Application::GetInstance().SetChatSuspended(true);
    }

    // From the LVGL task, which holds the lock.
    void UpdateDeepSleep() {
        const int minutes = deep_sleep_minutes_;
        if (!sleeping_ || minutes <= 0 || launcher_ == nullptr || battery_gauge_->charging())
            return;
        const int64_t now_ms = esp_timer_get_time() / 1000;
        if (now_ms - sleep_started_ms_ < int64_t{minutes} * 60 * 1000 || launcher_->NightLightOn())
            return;
        // Up again a little before the alarm, to start up and in case the clock
        // ran a little fast or slow while asleep (a minute, and 0.5% of the
        // time asleep; measured: 0.03% on the RTC clock this board uses).
        const int alarm_s = launcher_->SecondsToNextAlarm();
        int wake_s = 0;
        if (alarm_s >= 0) {
            const int margin_s = 60 + alarm_s / 200;
            if (alarm_s <= margin_s + 60)
                return;  // Too close: stay up for it
            wake_s = alarm_s - margin_s;
        }
        EnterDeepSleep(wake_s);
    }

    // Does not return. `wake_s`: seconds to a timer wake, 0 for none.
    void EnterDeepSleep(int wake_s) {
        ESP_LOGI(TAG, "Deep sleep, %s", wake_s > 0 ? "up for the alarm later" : "until touched");
        auto* codec = GetAudioCodec();
        codec->EnableInput(false);
        codec->EnableOutput(false);
        esp_lcd_panel_disp_on_off(panel_, false);
        esp_lcd_panel_disp_sleep(panel_, true);

        // Held through the sleep: the backlight off, the amplifier off (low is
        // on), the touch panel out of reset so it can wake the board.
        GetBacklight()->SetBrightness(0);
        const auto hold = [](gpio_num_t pin, int level) {
            gpio_reset_pin(pin);
            gpio_set_direction(pin, GPIO_MODE_OUTPUT);
            gpio_set_level(pin, level);
            gpio_hold_en(pin);
        };
        hold(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT ? 1 : 0);
        hold(AUDIO_CODEC_PA_PIN, 1);
        hold(TOUCH_RST_PIN, 1);
        gpio_deep_sleep_hold_en();

        // A touch (the panel pulls its interrupt low) or BOOT wakes it.
        esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
        for (gpio_num_t pin : {BOOT_BUTTON_GPIO, TOUCH_INT_PIN}) {
            rtc_gpio_pullup_en(pin);
            rtc_gpio_pulldown_dis(pin);
        }
        esp_sleep_enable_ext1_wakeup_io((1ULL << BOOT_BUTTON_GPIO) | (1ULL << TOUCH_INT_PIN),
                                        ESP_EXT1_WAKEUP_ANY_LOW);
        if (wake_s > 0)
            esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(wake_s) * 1000 * 1000);
        esp_deep_sleep_start();
    }

    // Out of a deep sleep: the pins it held are free again. Before anything
    // drives them.
    void ReleaseDeepSleepPins() {
        gpio_deep_sleep_hold_dis();
        for (gpio_num_t pin : {DISPLAY_BACKLIGHT_PIN, AUDIO_CODEC_PA_PIN, TOUCH_RST_PIN})
            gpio_hold_dis(pin);
        for (gpio_num_t pin : {BOOT_BUTTON_GPIO, TOUCH_INT_PIN}) {
            if (rtc_gpio_is_valid_gpio(pin))
                rtc_gpio_deinit(pin);
        }
        const uint32_t causes = esp_sleep_get_wakeup_causes();
        woke_for_alarm_ = (causes & (1u << ESP_SLEEP_WAKEUP_TIMER)) != 0;
        if (causes & ((1u << ESP_SLEEP_WAKEUP_TIMER) | (1u << ESP_SLEEP_WAKEUP_EXT1)))
            ESP_LOGI(TAG, "Out of a deep sleep (%s)",
                     woke_for_alarm_ ? "the alarm" : "touch or BOOT");
    }

    // Call with the display lock held.
    void WakeFromSleep() {
        if (!sleeping_)
            return;
        ESP_LOGI(TAG, "Waking up");
        sleeping_ = false;
        NoteActivity();
        if (sleep_cover_ != nullptr) {
            lv_obj_delete(sleep_cover_);
            sleep_cover_ = nullptr;
        }
        GetBacklight()->SetBrightness(brightness_before_sleep_ > 0 ? brightness_before_sleep_
                                                                   : 100);
        // Back as it was: suspended again if the app on screen owns the speaker.
        Application::GetInstance().SetChatSuspended(chat_suspended_before_sleep_);
    }

    // The status bar's battery icon sits under the full-screen eye face, so
    // show the level in the top-right corner, above the face.
    void InitializeBatteryIndicator() {
        {
            DisplayLockGuard lock(display_);
            lv_obj_t* box = lv_obj_create(lv_layer_top());
            lv_obj_remove_flag(box, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_remove_flag(box, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
            lv_obj_set_style_border_width(box, 0, 0);
            lv_obj_set_style_pad_all(box, 0, 0);
            lv_obj_set_style_pad_column(box, 4, 0);
            lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(box, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_align(box, LV_ALIGN_TOP_RIGHT, -8, 6);

            battery_text_ = lv_label_create(box);
            lv_obj_set_style_text_font(battery_text_, &BUILTIN_TEXT_FONT, 0);
            lv_label_set_text(battery_text_, "");
            battery_icon_ = lv_label_create(box);
            lv_obj_set_style_text_font(battery_icon_, &BUILTIN_ICON_FONT, 0);
            lv_label_set_text(battery_icon_, "");
        }

        esp_timer_create_args_t args = {};
        // Sample every second; the indicator follows every ten, or at once
        // when a charger comes or goes.
        args.callback = [](void* arg) {
            auto* self = static_cast<LcdwikiEs3c28pBoard*>(arg);
            const bool was_charging = self->battery_gauge_->charging();
            self->battery_gauge_->Sample();
            if (++self->battery_ticks_ % 10 == 0 ||
                self->battery_gauge_->charging() != was_charging) {
                self->UpdateBatteryIndicator();
            }
        };
        args.arg = this;
        args.name = "battery_ui";
        ESP_ERROR_CHECK(esp_timer_create(&args, &battery_timer_));
        ESP_ERROR_CHECK(esp_timer_start_periodic(battery_timer_, 1000 * 1000));
    }

    void UpdateBatteryIndicator() {
        int level;
        bool charging, discharging;
        if (!GetBatteryLevel(level, charging, discharging)) return;
        if (level < 0) level = 0;
        if (level > 100) level = 100;
        // Logged on change, so charging can be checked over USB.
        if (level != logged_level_ || charging != logged_charging_) {
            logged_level_ = level;
            logged_charging_ = charging;
            ESP_LOGI(TAG, "Battery %d%%%s, %d mV (charge offset %d)", level,
                     charging ? ", charging" : "", battery_gauge_->millivolts(),
                     battery_gauge_->charge_offset_mv());
        }

        static const char* const kLevels[] = {
            MATERIAL_SYMBOLS_BATTERY_ANDROID_0,       MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_1,
            MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_2, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_3,
            MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_4, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_5,
            MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_6, MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_FULL,
        };
        const char* icon;
        lv_color_t color;
        if (charging) {
            icon = MATERIAL_SYMBOLS_BATTERY_ANDROID_FRAME_BOLT;
            color = lv_color_hex(0x66BB6A);
        } else {
            // Same buckets as the standard status bar.
            int index = level <= 0 ? 0 : (level >= 100 ? 7 : 1 + ((level - 1) * 6 / 99));
            icon = kLevels[index];
            color = level <= 15 ? lv_color_hex(0xEF5350) : lv_color_white();
        }

        char text[8];
        snprintf(text, sizeof(text), "%d%%", level);
        DisplayLockGuard lock(display_);
        lv_label_set_text(battery_icon_, icon);
        lv_label_set_text(battery_text_, text);
        lv_obj_set_style_text_color(battery_icon_, color, 0);
        lv_obj_set_style_text_color(battery_text_, color, 0);
        if (launcher_ != nullptr)
            launcher_->SetCharging(charging);
    }

    // The touch panel reports portrait coordinates; the screen runs landscape.
    static void TouchToScreen(uint16_t raw_x, uint16_t raw_y, int &sx, int &sy) {
        sx = TOUCH_SWAP_XY ? raw_y : raw_x;
        sy = TOUCH_SWAP_XY ? raw_x : raw_y;
        if (TOUCH_MIRROR_X) sx = DISPLAY_WIDTH - 1 - sx;
        if (TOUCH_MIRROR_Y) sy = DISPLAY_HEIGHT - 1 - sy;
    }

    // An on-screen talk button over the eye face, on the top layer. It does
    // what BOOT does; its look follows the device state (see UpdateTalkButton).
    // Call with the display lock held.
    void InitializeTalkButton() {
        talk_button_ = lv_obj_create(lv_layer_top());
        lv_obj_remove_flag(talk_button_, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(talk_button_, [](lv_event_t*) {
            Application::GetInstance().ToggleChatState();
        }, LV_EVENT_CLICKED, nullptr);
        lv_obj_set_style_transform_pivot_x(talk_button_, TALK_BUTTON_SIZE / 2, 0);
        lv_obj_set_style_transform_pivot_y(talk_button_, TALK_BUTTON_SIZE / 2, 0);
        lv_obj_set_style_transform_scale(talk_button_, 230, LV_STATE_PRESSED);
        lv_obj_set_size(talk_button_, TALK_BUTTON_SIZE, TALK_BUTTON_SIZE);
        lv_obj_set_style_radius(talk_button_, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_width(talk_button_, 2, 0);
        lv_obj_set_style_border_color(talk_button_, lv_color_white(), 0);
        lv_obj_set_style_border_opa(talk_button_, LV_OPA_50, 0);
        lv_obj_set_style_pad_all(talk_button_, 0, 0);
        lv_obj_align(talk_button_, LV_ALIGN_BOTTOM_RIGHT, -TALK_BUTTON_MARGIN, -TALK_BUTTON_MARGIN);

        talk_icon_ = lv_label_create(talk_button_);
        lv_obj_set_style_text_font(talk_icon_, &font_material_symbols_30_4, 0);
        lv_obj_set_style_text_color(talk_icon_, lv_color_white(), 0);
        lv_label_set_text(talk_icon_, MATERIAL_SYMBOLS_MIC);
        lv_obj_center(talk_icon_);
        UpdateTalkButton(kDeviceStateIdle);
        // Follow the device state from the LVGL task, which holds the lock.
        lv_timer_create([](lv_timer_t* t) {
            auto* self = static_cast<LcdwikiEs3c28pBoard*>(lv_timer_get_user_data(t));
            self->UpdateTalkButton(Application::GetInstance().GetDeviceState());
            self->UpdateStoryScreen();
            self->UpdateAutoSleep();
            self->UpdateDeepSleep();
        }, 100, this);
    }

    // The button shows what a tap will do: blue mic to talk, green while
    // listening, orange while the bot speaks (a tap interrupts it), grey when
    // busy. While a song or story plays it becomes a red stop button; the tap
    // takes the same path as BOOT, which ends playback and returns to idle.
    void UpdateTalkButton(DeviceState state) {
        if (talk_button_ == nullptr || state == talk_button_state_) return;
        talk_button_state_ = state;
        uint32_t color;
        const char* icon = MATERIAL_SYMBOLS_MIC;
        switch (state) {
            case kDeviceStateListening: color = 0x2E7D32; break;
            case kDeviceStateSpeaking: color = 0xEF6C00; break;
            case kDeviceStateNotifying:
                color = 0xC62828;
                icon = MATERIAL_SYMBOLS_STOP;
                break;
            case kDeviceStateIdle: color = 0x1565C0; break;
            default: color = 0x546E7A; break;
        }
        lv_obj_set_style_bg_color(talk_button_, lv_color_hex(color), 0);
        lv_obj_set_style_bg_opa(talk_button_, LV_OPA_COVER, 0);
        lv_label_set_text(talk_icon_, icon);
    }

    void InitializeBatteryMonitor() {
        // GPIO9 through a 200k/200k divider.
        battery_gauge_ = new BatteryGauge(ADC_UNIT_1, ADC_CHANNEL_8, 2.0f);
    }

    // LVGL pointer input from the FT6336G. Runs in the LVGL task.
    static void TouchRead(lv_indev_t* indev, lv_indev_data_t* data) {
        auto* self = static_cast<LcdwikiEs3c28pBoard*>(lv_indev_get_user_data(indev));
        bool touched;
        uint16_t x, y;
        if (!self->touch_.Read(touched, x, y)) touched = false;

        const int64_t now_ms = esp_timer_get_time() / 1000;
        // Asleep: a touch wakes the board, and that touch goes nowhere else.
        if (touched && self->sleeping_) {
            self->WakeFromSleep();
            self->swallow_touch_ = true;
        }
        // Dark for a story: a touch lights the screen, and does nothing else.
        if (touched && self->story_dark_) {
            self->LightStoryScreen();
            self->swallow_touch_ = true;
        }
        if (self->swallow_touch_) {
            if (!touched)
                self->swallow_touch_ = false;
            data->state = LV_INDEV_STATE_RELEASED;
            return;
        }
        if (touched) {
            int sx, sy;
            TouchToScreen(x, y, sx, sy);
            data->point.x = sx;
            data->point.y = sy;
            data->state = LV_INDEV_STATE_PRESSED;
            self->last_touch_ms_ = now_ms;
            self->last_sx_ = sx;
            self->last_sy_ = sy;
            if (!self->touch_down_) {
                self->touch_down_ = true;
                self->touch_down_ms_ = now_ms;
                ESP_LOGI(TAG, "Touch raw=(%u,%u) screen=(%d,%d)", x, y, sx, sy);
            }
        } else if (self->touch_down_ && now_ms - self->last_touch_ms_ < kReleaseHoldMs) {
            data->point.x = self->last_sx_;
            data->point.y = self->last_sy_;
            data->state = LV_INDEV_STATE_PRESSED;
        } else {
            data->state = LV_INDEV_STATE_RELEASED;
            if (self->touch_down_) {
                self->touch_down_ = false;
                // Hold for 3 s in the chatbot: WiFi configuration. Not in the
                // other apps, where a long press is just a slow tap or a scroll.
                bool in_chat = self->launcher_ == nullptr ||
                               self->launcher_->current() == Launcher::App::kChat;
                if (in_chat && now_ms - self->touch_down_ms_ > 3000) {
                    Application::GetInstance().Schedule([self]() { self->EnterWifiConfigMode(); });
                }
            }
        }
    }

    void InitializeTouch() {
        // The ES3N28P variant has no touch panel.
        if (i2c_master_probe(codec_i2c_bus_, TOUCH_I2C_ADDR, 100) != ESP_OK) {
            ESP_LOGI(TAG, "No touch panel found");
            return;
        }
        if (!touch_.Init(codec_i2c_bus_, TOUCH_I2C_ADDR)) return;
        {
            DisplayLockGuard lock(display_);
            touch_indev_ = lv_indev_create();
            lv_indev_set_type(touch_indev_, LV_INDEV_TYPE_POINTER);
            lv_indev_set_read_cb(touch_indev_, TouchRead);
            lv_indev_set_user_data(touch_indev_, this);
            InitializeTalkButton();
            // Hide the chatbot UI (robot eyes) that the app shows first, until
            // the launcher's welcome screen replaces it.
            boot_cover_ = lv_obj_create(lv_layer_sys());
            lv_obj_remove_style_all(boot_cover_);
            lv_obj_set_size(boot_cover_, LV_PCT(100), LV_PCT(100));
            lv_obj_set_style_bg_color(boot_cover_, lv_color_black(), 0);
            lv_obj_set_style_bg_opa(boot_cover_, LV_OPA_COVER, 0);
        }
        // The launcher needs the display's UI, which the app builds after the
        // board, so create it from the main loop.
        Application::GetInstance().Schedule([this]() { InitializeLauncher(); });
    }

    void InitializeSdCard() {
        sdmmc_host_t host = SDMMC_HOST_DEFAULT();
        host.slot = SDMMC_HOST_SLOT_1;
        host.max_freq_khz = SDMMC_FREQ_DEFAULT;

        sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
        slot.width = 4;
        slot.clk = SD_CLK_PIN;
        slot.cmd = SD_CMD_PIN;
        slot.d0 = SD_D0_PIN;
        slot.d1 = SD_D1_PIN;
        slot.d2 = SD_D2_PIN;
        slot.d3 = SD_D3_PIN;
        slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

        esp_vfs_fat_sdmmc_mount_config_t mount_config = {};
        mount_config.format_if_mount_failed = false;
        mount_config.max_files = 4;
        mount_config.allocation_unit_size = 16 * 1024;

        sdmmc_card_t* card = nullptr;
        esp_err_t ret = esp_vfs_fat_sdmmc_mount(SD_MOUNT_POINT, &host, &slot, &mount_config, &card);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "No SD card mounted: %s", esp_err_to_name(ret));
            return;
        }
        sd_mounted_ = true;
        ESP_LOGI(TAG, "SD card mounted at %s (%llu MB)", SD_MOUNT_POINT,
                 static_cast<unsigned long long>(card->csd.capacity) * card->csd.sector_size / (1024 * 1024));
    }

    void InitializeLauncher() {
        auto& app = Application::GetInstance();
        music_player_ = new LocalMusicPlayer(app.GetAudioService(), GetAudioCodec()->output_sample_rate());
        launcher_ = new Launcher(display_, music_player_, sd_mounted_ ? SD_MOUNT_POINT : "",
                                 [this](Launcher::App current) {
                                     // The talk button belongs to the chatbot app.
                                     if (current == Launcher::App::kChat) {
                                         lv_obj_remove_flag(talk_button_, LV_OBJ_FLAG_HIDDEN);
                                     } else {
                                         lv_obj_add_flag(talk_button_, LV_OBJ_FLAG_HIDDEN);
                                     }
                                 });
        DisplayLockGuard lock(display_);
        apps::SettingsHooks hooks;
        hooks.sleep_now = [this]() { EnterSleep(); };
        hooks.auto_sleep_minutes = [this]() { return auto_sleep_minutes_.load(); };
        hooks.set_auto_sleep_minutes = [this](int minutes) {
            auto_sleep_minutes_ = minutes;
            NoteActivity();  // A fresh count from now
            Settings("power", true).SetInt("sleep_min", minutes);
        };
        hooks.deep_sleep_minutes = [this]() { return deep_sleep_minutes_.load(); };
        hooks.set_deep_sleep_minutes = [this](int minutes) {
            deep_sleep_minutes_ = minutes;
            Settings("power", true).SetInt("deep_min", minutes);
        };
        hooks.story_screen_off = [this]() { return story_screen_off_.load(); };
        hooks.set_story_screen_off = [this](bool off) {
            story_screen_off_ = off;
            Settings("power", true).SetInt("story_dark", off ? 1 : 0);
        };
        hooks.wifi_setup = [this]() {
            Application::GetInstance().Schedule([this]() { EnterWifiConfigMode(); });
        };
        // From the LVGL task, which holds the display lock.
        hooks.wake_up = [this]() {
            NoteActivity();
            WakeFromSleep();
            LightStoryScreen();
        };
        hooks.set_night_light = [this](bool on, uint32_t rgb) {
            Application::GetInstance().Schedule([this, on, rgb]() {
                static_cast<NightLightLed*>(GetLed())->SetNightLight(on, rgb);
            });
        };
        launcher_->SetSettingsHooks(std::move(hooks));
        lv_obj_delete(boot_cover_);
        boot_cover_ = nullptr;
        // Up early for the alarm: dark until it rings.
        if (woke_for_alarm_)
            EnterSleep();
    }

    void InitializeI2c() {
        i2c_master_bus_config_t i2c_bus_cfg = {
            .i2c_port = AUDIO_CODEC_I2C_NUM,
            .sda_io_num = AUDIO_CODEC_I2C_SDA_PIN,
            .scl_io_num = AUDIO_CODEC_I2C_SCL_PIN,
            .clk_source = I2C_CLK_SRC_DEFAULT,
            .glitch_ignore_cnt = 7,
            .intr_priority = 0,
            .trans_queue_depth = 0,
            .flags = {
                .enable_internal_pullup = 1,
            },
        };
        ESP_ERROR_CHECK(i2c_new_master_bus(&i2c_bus_cfg, &codec_i2c_bus_));
    }

    void InitializeSpi() {
        spi_bus_config_t buscfg = {};
        buscfg.mosi_io_num = DISPLAY_MOSI_PIN;
        buscfg.miso_io_num = DISPLAY_MIS0_PIN;
        buscfg.sclk_io_num = DISPLAY_SCK_PIN;
        buscfg.quadwp_io_num = GPIO_NUM_NC;
        buscfg.quadhd_io_num = GPIO_NUM_NC;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(LCD_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeButtons() {
        boot_button_.OnClick([this]() {
            NoteActivity();
            if (sleeping_) {
                DisplayLockGuard lock(display_);
                WakeFromSleep();
                return;
            }
            if (story_dark_) {
                DisplayLockGuard lock(display_);
                LightStoryScreen();
                return;
            }
            if (launcher_ != nullptr && launcher_->HandleBootButton()) {
                return;  // play/pause in the music app
            }
            auto &app = Application::GetInstance();
            if (app.GetDeviceState() == kDeviceStateStarting) {
                EnterWifiConfigMode();
            }
            app.ToggleChatState();
        });
    }

    void InitializeLcdDisplay() {
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;
        // 液晶屏控制IO初始化
        ESP_LOGD(TAG, "Install panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = DISPLAY_CS_PIN;
        io_config.dc_gpio_num = DISPLAY_DC_PIN;
        io_config.spi_mode = DISPLAY_SPI_MODE;
        io_config.pclk_hz = DISPLAY_SPI_SCLK_HZ;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 8;
        io_config.lcd_param_bits = 8;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(LCD_SPI_HOST, &io_config, &panel_io));

        // 初始化液晶屏驱动芯片
        ESP_LOGD(TAG, "Install LCD driver");
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = DISPLAY_RST_PIN;
        panel_config.rgb_ele_order = DISPLAY_RGB_ORDER;
        panel_config.bits_per_pixel = 16;
        ESP_ERROR_CHECK(esp_lcd_new_panel_ili9341(panel_io, &panel_config, &panel));
        ESP_LOGI(TAG, "Install LCD driver ILI9341");
        esp_lcd_panel_reset(panel);

        esp_lcd_panel_init(panel);
        esp_lcd_panel_invert_color(panel, DISPLAY_INVERT_COLOR);
        esp_lcd_panel_swap_xy(panel, DISPLAY_SWAP_XY);
        esp_lcd_panel_mirror(panel, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y);
        panel_ = panel;
        display_ = new EyeDisplay(panel_io, panel,
            DISPLAY_WIDTH, DISPLAY_HEIGHT,
            DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y,
            DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
    }

    void InitializeTools() {
    }

    // What Settings saved: the brightness (100 until set there), sleeping by
    // itself, the deep sleep and the screen during stories.
    void LoadSettings() {
        GetBacklight()->SetBrightness(Settings("display").GetInt("brightness", 100));
        Settings power("power");
        auto_sleep_minutes_ = power.GetInt("sleep_min", 2);
        deep_sleep_minutes_ = power.GetInt("deep_min", 15);
        story_screen_off_ = power.GetInt("story_dark", 1) != 0;
        ESP_LOGI(TAG, "Auto sleep %d min, deep sleep %d min, story screen off %d",
                 auto_sleep_minutes_.load(), deep_sleep_minutes_.load(),
                 story_screen_off_.load() ? 1 : 0);
    }

public:
    LcdwikiEs3c28pBoard(): boot_button_(BOOT_BUTTON_GPIO)
    {
        ReleaseDeepSleepPins();
        InitializeI2c();
        InitializeBatteryMonitor();
        InitializeSpi();
        InitializeLcdDisplay();
        InitializeSdCard();
        InitializeTouch();
        InitializeBatteryIndicator();
        InitializeButtons();
        InitializeTools();
        LoadSettings();
    }

    virtual Led *GetLed() override {
        static NightLightLed led(BUILTIN_LED_GPIO);
        return &led;
    }

    virtual AudioCodec* GetAudioCodec() override {
        static Es8311AudioCodec audio_codec(codec_i2c_bus_, AUDIO_CODEC_I2C_NUM,
            AUDIO_INPUT_SAMPLE_RATE, AUDIO_OUTPUT_SAMPLE_RATE, AUDIO_I2S_GPIO_MCLK, AUDIO_I2S_GPIO_BCLK,
            AUDIO_I2S_GPIO_WS, AUDIO_I2S_GPIO_DOUT, AUDIO_I2S_GPIO_DIN, AUDIO_CODEC_PA_PIN,
            AUDIO_CODEC_ES8311_ADDR, true, true);
        return &audio_codec;
    }

    virtual Display *GetDisplay() override { return display_; }

    virtual Backlight *GetBacklight() override {
        static PwmBacklight backlight(DISPLAY_BACKLIGHT_PIN, DISPLAY_BACKLIGHT_OUTPUT_INVERT);
        return &backlight;
    }

    virtual bool GetBatteryLevel(int &level, bool& charging, bool& discharging) override {
        // Read from the esp_timer task that samples it; plain ints, a stale
        // value at worst.
        level = battery_gauge_->level();
        if (level < 0)
            return false;  // still settling
        charging = battery_gauge_->charging();
        discharging = !charging;
        return true;
    }
};

DECLARE_BOARD(LcdwikiEs3c28pBoard);
