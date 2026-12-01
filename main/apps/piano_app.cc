#include "piano_app.h"

#include <utility>
#include <vector>

#include <esp_log.h>
#include <esp_timer.h>

#include "application.h"
#include "board.h"
#include "material_symbols.h"
#include "ui_helpers.h"

#define TAG "PianoApp"

namespace apps {

namespace {

constexpr const char* kNames[kPianoKeys] = {"Đô", "Rê", "Mi", "Fa", "Sol", "La", "Si", "Đô"};
constexpr const char* kLetters[kPianoKeys] = {"C", "D", "E", "F", "G", "A", "B", "C"};
constexpr uint32_t kKeyColors[kPianoKeys] = {0xE53935, 0xFB8C00, 0xFDD835, 0x43A047,
                                             0x00ACC1, 0x1E88E5, 0x8E24AA, 0xD81B60};
constexpr int kChunkMs = 20;  // Short, so a new note starts with little delay

}  // namespace

PianoApp::PianoApp(std::function<void()> on_exit) : on_exit_(std::move(on_exit)) {
    screen_ = MakeScreen();
    const int width = LV_HOR_RES;
    const int height = LV_VER_RES;

    lv_obj_t* bar = MakeTopBar(screen_, MATERIAL_SYMBOLS_HOME, [this]() { on_exit_(); });
    lv_obj_t* title = lv_label_create(bar);
    lv_label_set_text(title, "Piano");
    lv_obj_align(title, LV_ALIGN_LEFT_MID, kTopBarTitleLeft, 0);

    // One touch area over all the keys, so a finger can slide along them.
    const int margin = 2, gap = 3, top = kTopBar + 4;
    keyboard_ = lv_obj_create(screen_);
    PlainBox(keyboard_);
    lv_obj_set_style_bg_opa(keyboard_, LV_OPA_TRANSP, 0);
    lv_obj_set_size(keyboard_, width - 2 * margin, height - top - margin);
    lv_obj_set_pos(keyboard_, margin, top);
    lv_obj_add_flag(keyboard_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(keyboard_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    for (lv_event_code_t code :
         {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST}) {
        BindEvent(keyboard_, code, [this, code]() { OnTouch(code); });
    }

    const int key_w = (width - 2 * margin - (kPianoKeys - 1) * gap) / kPianoKeys;
    const int key_h = height - top - margin;
    for (int i = 0; i < kPianoKeys; ++i) {
        lv_obj_t* key = lv_obj_create(keyboard_);
        PlainBox(key);
        lv_obj_remove_flag(key, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(key, key_w, key_h);
        lv_obj_set_pos(key, i * (key_w + gap), 0);
        lv_obj_set_style_radius(key, 8, 0);
        lv_obj_set_style_bg_color(key, lv_color_hex(kKeyColors[i]), 0);
        // Pressed: lit up white, so the child sees which key sounds.
        lv_obj_set_style_bg_color(key, lv_color_white(), LV_STATE_CHECKED);

        lv_obj_t* letter = lv_label_create(key);
        lv_label_set_text(letter, kLetters[i]);
        lv_obj_set_style_text_color(letter, lv_color_hex(0x101418), 0);
        lv_obj_align(letter, LV_ALIGN_BOTTOM_MID, 0, -34);
        lv_obj_t* name = lv_label_create(key);
        lv_label_set_text(name, kNames[i]);
        lv_obj_set_style_text_color(name, lv_color_hex(0x101418), 0);
        lv_obj_align(name, LV_ALIGN_BOTTOM_MID, 0, -8);
        keys_[i] = key;
    }

    xTaskCreatePinnedToCore([](void* arg) { static_cast<PianoApp*>(arg)->Run(); }, "piano", 4096,
                            this, 3, &task_, 1);
}

void PianoApp::OnHide() {
    Highlight(kNone);
    Play(kNone);
}

void PianoApp::OnTouch(lv_event_code_t code) {
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        Highlight(kNone);  // The note rings on, like a piano's
        return;
    }
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr)
        return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_area_t coords;
    lv_obj_get_coords(keyboard_, &coords);
    const int w = lv_area_get_width(&coords);
    if (w <= 0 || point.y < coords.y1 || point.y > coords.y2)
        return;
    int key = (point.x - coords.x1) * kPianoKeys / w;
    if (key < 0 || key >= kPianoKeys)
        return;
    if (key == pressed_key_)
        return;  // Still on the same key
    Highlight(key);
    Play(key);
}

void PianoApp::Highlight(int key) {
    if (pressed_key_ != kNone)
        lv_obj_remove_state(keys_[pressed_key_], LV_STATE_CHECKED);
    pressed_key_ = key;
    if (key != kNone)
        lv_obj_add_state(keys_[key], LV_STATE_CHECKED);
}

void PianoApp::Play(int key) {
    if (task_ == nullptr)
        return;
    request_.store((++request_count_ << 4) | static_cast<uint32_t>(key + 1));
    // Drops what is queued of the last note, and wakes the task if it waits
    // for room in the queue.
    Application::GetInstance().GetAudioService().ResetDecoder();
    xTaskNotifyGive(task_);
}

void PianoApp::Run() {
    auto& audio = Application::GetInstance().GetAudioService();
    const int sample_rate = Board::GetInstance().GetAudioCodec()->output_sample_rate();
    const size_t chunk = static_cast<size_t>(sample_rate) * kChunkMs / 1000;
    ESP_LOGI(TAG, "Notes at %d Hz", sample_rate);
    uint32_t handled = 0;
    bool timed = false;
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint32_t request;
        while ((request = request_.load()) != handled) {
            handled = request;
            const int key = static_cast<int>(request & 0xF) - 1;
            if (key == kNone)
                continue;  // Stop: the reset already cut the note
            PianoNote note(PianoFrequency(key), sample_rate);
            // Until it ends or another request comes.
            while (!note.done() && request_.load() == request) {
                std::vector<int16_t> pcm(chunk);
                const int64_t start_us = esp_timer_get_time();
                pcm.resize(note.Render(pcm.data(), pcm.size()));
                if (!timed) {
                    ESP_LOGI(TAG, "A %d ms chunk takes %d us to make", kChunkMs,
                             static_cast<int>(esp_timer_get_time() - start_us));
                    timed = true;
                }
                if (!audio.PushPcmToPlaybackQueue(std::move(pcm)))
                    break;  // Cut off
            }
        }
    }
}

}  // namespace apps
