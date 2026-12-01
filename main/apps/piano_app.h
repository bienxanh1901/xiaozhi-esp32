#pragma once

#include <atomic>
#include <cstdint>
#include <functional>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <lvgl.h>

#include "app_logic.h"

namespace apps {

/**
 * The Piano app: eight colored keys, C4 to C5 (Đô Rê Mi Fa Sol La Si Đô).
 * A touch plays its key; sliding the finger plays each key it reaches. The
 * notes are made on the device, so they need no sound files.
 *
 * The UI runs in the LVGL context; a small task makes the samples and feeds
 * the audio service. A new note cuts off the one playing. The launcher
 * suspends the chatbot while the piano is open, as it does for the games.
 */
class PianoApp {
public:
    explicit PianoApp(std::function<void()> on_exit);

    lv_obj_t* screen() const { return screen_; }
    // Called when the app closes: stops the note playing.
    void OnHide();

private:
    static constexpr int kNone = -1;

    std::function<void()> on_exit_;
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* keyboard_ = nullptr;
    lv_obj_t* keys_[kPianoKeys] = {};
    int pressed_key_ = kNone;
    // The latest request for the task: a count in the high bits, so every
    // request differs, and the key + 1 in the low four (0: stop).
    std::atomic<uint32_t> request_{0};
    uint32_t request_count_ = 0;
    TaskHandle_t task_ = nullptr;

    void OnTouch(lv_event_code_t code);
    void Highlight(int key);
    // Plays `key`, or stops with kNone, cutting off the note playing.
    void Play(int key);
    void Run();
};

}  // namespace apps
