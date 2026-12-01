#include "draw_app.h"

#include <utility>

#include <esp_heap_caps.h>
#include <esp_log.h>

#include "app_logic.h"
#include "material_symbols.h"
#include "ui_helpers.h"

#define TAG "DrawApp"

namespace apps {

namespace {

constexpr int kToolbar = 44;
constexpr uint32_t kPage = 0xFFFFFF;
// Seven paints, then the eraser (the page color).
constexpr uint32_t kColors[] = {0xE53935, 0xFB8C00, 0xFDD835, 0x43A047,
                                0x1E88E5, 0x8E24AA, 0x000000, kPage};
constexpr int kColorCount = sizeof(kColors) / sizeof(kColors[0]);
constexpr int kEraser = kColorCount - 1;
constexpr int kRadii[] = {2, 5, 10};
constexpr int kSizeCount = sizeof(kRadii) / sizeof(kRadii[0]);

uint16_t ToPixel(uint32_t rgb) { return lv_color_to_u16(lv_color_hex(rgb)); }

}  // namespace

DrawApp::DrawApp(std::function<void()> on_exit) : on_exit_(std::move(on_exit)) {
    screen_ = MakeScreen();
    width_ = LV_HOR_RES;
    height_ = LV_VER_RES - kToolbar;

    // The page. The toolbar is at the bottom: the top-right corner may show the
    // battery status, which the page can run under.
    canvas_ = lv_canvas_create(screen_);
    const size_t bytes = static_cast<size_t>(width_) * height_ * sizeof(uint16_t);
    pixels_ = static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (pixels_ == nullptr) {
        pixels_ = static_cast<uint16_t*>(heap_caps_malloc(bytes, MALLOC_CAP_8BIT));
    }
    if (pixels_ != nullptr) {
        lv_canvas_set_buffer(canvas_, pixels_, width_, height_, LV_COLOR_FORMAT_RGB565);
        stride_ = lv_canvas_get_draw_buf(canvas_)->header.stride / sizeof(uint16_t);
        Clear();
    } else {
        ESP_LOGE(TAG, "No memory for the page (%u bytes)", static_cast<unsigned>(bytes));
    }
    lv_obj_set_pos(canvas_, 0, 0);
    lv_obj_add_flag(canvas_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(canvas_, LV_OBJ_FLAG_GESTURE_BUBBLE);
    for (lv_event_code_t code :
         {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST}) {
        BindEvent(canvas_, code, [this, code]() { OnTouch(code); });
    }

    // The toolbar: home, the paints and eraser, the brush size, clear.
    lv_obj_t* bar = lv_obj_create(screen_);
    PlainBox(bar);
    lv_obj_set_size(bar, width_, kToolbar);
    lv_obj_set_pos(bar, 0, height_);
    lv_obj_set_style_bg_color(bar, lv_color_hex(kSurface), 0);

    const int button_h = kToolbar - 6;
    lv_obj_t* home =
        MakeIconButton(bar, MATERIAL_SYMBOLS_HOME, 46, button_h, [this]() { on_exit_(); });
    lv_obj_set_ext_click_area(home, 3);
    lv_obj_align(home, LV_ALIGN_LEFT_MID, 3, 0);
    lv_obj_t* clear =
        MakeIconButton(bar, MATERIAL_SYMBOLS_DELETE, 42, button_h, [this]() { Clear(); });
    lv_obj_set_style_bg_color(clear, lv_color_hex(0xC62828), 0);
    lv_obj_align(clear, LV_ALIGN_RIGHT_MID, -3, 0);
    lv_obj_t* size = MakeIconButton(bar, "", 38, button_h, [this]() { CycleSize(); });
    lv_obj_align(size, LV_ALIGN_RIGHT_MID, -3 - 42 - 3, 0);
    lv_obj_delete(lv_obj_get_child(size, 0));  // The dot shows the size instead
    size_dot_ = lv_obj_create(size);
    PlainBox(size_dot_);
    lv_obj_set_style_radius(size_dot_, LV_RADIUS_CIRCLE, 0);
    lv_obj_remove_flag(size_dot_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_center(size_dot_);

    // The swatches share the room between home and the size button.
    const int left = 3 + 46 + 4, right = width_ - (3 + 42 + 3 + 38 + 4);
    const int cell = (right - left) / kColorCount, dot = cell - 4;
    for (int i = 0; i < kColorCount; ++i) {
        lv_obj_t* swatch = lv_obj_create(bar);
        PlainBox(swatch);
        lv_obj_set_size(swatch, dot, dot);
        lv_obj_set_pos(swatch, left + i * cell + (cell - dot) / 2, (kToolbar - dot) / 2);
        lv_obj_set_style_radius(swatch, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(swatch, lv_color_hex(kColors[i]), 0);
        lv_obj_set_style_border_color(swatch, lv_color_white(), 0);
        lv_obj_set_style_border_width(swatch, 3, LV_STATE_CHECKED);
        lv_obj_set_style_outline_color(swatch, lv_color_hex(kAccent), LV_STATE_CHECKED);
        lv_obj_set_style_outline_width(swatch, 2, LV_STATE_CHECKED);
        lv_obj_add_flag(swatch, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_ext_click_area(swatch, 3);
        if (i == kEraser) {
            // The eraser: a white dot with the delete-letter icon.
            lv_obj_t* icon = MakeIconLabel(swatch, MATERIAL_SYMBOLS_CLOSE, 0x37474F);
            lv_obj_set_style_transform_scale(icon, 256 * 2 / 3, 0);
            lv_obj_center(icon);
        }
        BindClick(swatch, [this, i]() { SelectColor(i); });
        swatches_[i] = swatch;
    }

    SelectColor(0);
    size_index_ = kSizeCount - 1;
    CycleSize();  // To the first size, drawing the dot
}

DrawApp::~DrawApp() {
    lv_obj_delete(screen_);  // The canvas first: it points at the pixels
    heap_caps_free(pixels_);
}

void DrawApp::SelectColor(int index) {
    color_ = ToPixel(kColors[index]);
    for (int i = 0; i < kColorCount; ++i) {
        if (i == index) {
            lv_obj_add_state(swatches_[i], LV_STATE_CHECKED);
        } else {
            lv_obj_remove_state(swatches_[i], LV_STATE_CHECKED);
        }
    }
    if (size_dot_ != nullptr) {
        lv_obj_set_style_bg_color(size_dot_,
                                  lv_color_hex(index == kEraser ? 0xFFFFFF : kColors[index]), 0);
    }
}

void DrawApp::CycleSize() {
    size_index_ = (size_index_ + 1) % kSizeCount;
    const int diameter = 2 * kRadii[size_index_] + 2;
    lv_obj_set_size(size_dot_, diameter, diameter);
    lv_obj_center(size_dot_);
}

void DrawApp::Clear() {
    if (pixels_ == nullptr)
        return;
    const uint16_t page = ToPixel(kPage);
    for (int y = 0; y < height_; ++y) {
        uint16_t* row = pixels_ + static_cast<size_t>(y) * stride_;
        for (int x = 0; x < width_; ++x)
            row[x] = page;
    }
    lv_obj_invalidate(canvas_);
}

void DrawApp::OnTouch(lv_event_code_t code) {
    if (pixels_ == nullptr)
        return;
    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        drawing_ = false;
        return;
    }
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr)
        return;
    lv_point_t point;
    lv_indev_get_point(indev, &point);
    lv_area_t coords;
    lv_obj_get_coords(canvas_, &coords);
    point.x -= coords.x1;
    point.y -= coords.y1;
    if (code == LV_EVENT_PRESSED || !drawing_) {
        last_ = point;
        drawing_ = true;
    }
    PaintArea changed = PaintStroke(pixels_, width_, height_, stride_, last_.x, last_.y, point.x,
                                    point.y, kRadii[size_index_], color_);
    last_ = point;
    if (changed.empty())
        return;
    // Redraw only what changed: the whole page is slow to send to the panel.
    lv_area_t area = {
        static_cast<int32_t>(coords.x1 + changed.x1), static_cast<int32_t>(coords.y1 + changed.y1),
        static_cast<int32_t>(coords.x1 + changed.x2), static_cast<int32_t>(coords.y1 + changed.y2)};
    lv_obj_invalidate_area(canvas_, &area);
}

}  // namespace apps
