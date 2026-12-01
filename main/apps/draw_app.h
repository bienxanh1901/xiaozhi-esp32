#pragma once

#include <cstdint>
#include <functional>

#include <lvgl.h>

namespace apps {

/**
 * The Draw app: finger painting on a white page, with seven colors, three
 * brush sizes, an eraser and a button that clears the page. The page stays
 * when the app closes. Its pixels live in PSRAM when the board has it.
 * Everything runs in the LVGL context.
 */
class DrawApp {
public:
    explicit DrawApp(std::function<void()> on_exit);
    ~DrawApp();

    lv_obj_t* screen() const { return screen_; }

private:
    std::function<void()> on_exit_;
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* canvas_ = nullptr;
    uint16_t* pixels_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    int stride_ = 0;  // Pixels per row
    uint16_t color_ = 0;
    int size_index_ = 1;
    lv_obj_t* size_dot_ = nullptr;
    lv_obj_t* swatches_[8] = {};
    lv_point_t last_ = {};
    bool drawing_ = false;

    void SelectColor(int index);
    void CycleSize();
    void Clear();
    void OnTouch(lv_event_code_t code);
};

}  // namespace apps
