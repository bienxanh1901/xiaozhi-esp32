// app_board.h uses the pins and the tag.
#include "config.h"
#define TAG "LCDWikiES3C35P"

#include "app_board.h"
#include "mcp_server.h"

#include <algorithm>

#include <driver/spi_common.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_interface.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_st77922.h>

// The ST77922 is a portrait panel and cannot swap its axes. This stands in for
// it as a landscape panel: each strip is turned a quarter in memory and sent on.
// The strip's own transfer reports when it is done, as without it.
class LandscapePanel {
public:
    // Strips of up to `max_pixels`, one at a time.
    static esp_lcd_panel_handle_t Create(esp_lcd_panel_handle_t panel, size_t max_pixels) {
        auto* self = new LandscapePanel(panel, max_pixels);
        return &self->base_;
    }

private:
    esp_lcd_panel_t base_ = {};  // First: the handle points at it
    esp_lcd_panel_handle_t panel_;
    size_t max_pixels_;
    uint16_t* strip_;

    LandscapePanel(esp_lcd_panel_handle_t panel, size_t max_pixels)
        : panel_(panel), max_pixels_(max_pixels) {
        strip_ = static_cast<uint16_t*>(
            heap_caps_malloc(max_pixels * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        ESP_ERROR_CHECK(strip_ != nullptr ? ESP_OK : ESP_ERR_NO_MEM);
        base_.user_data = this;
        base_.draw_bitmap = Draw;
        base_.disp_on_off = [](esp_lcd_panel_t* p, bool on) {
            return esp_lcd_panel_disp_on_off(From(p)->panel_, on);
        };
        base_.disp_sleep = [](esp_lcd_panel_t* p, bool sleep) {
            return esp_lcd_panel_disp_sleep(From(p)->panel_, sleep);
        };
        base_.invert_color = [](esp_lcd_panel_t* p, bool invert) {
            return esp_lcd_panel_invert_color(From(p)->panel_, invert);
        };
        // Turned here, not by the panel.
        base_.mirror = [](esp_lcd_panel_t*, bool, bool) { return ESP_OK; };
        base_.swap_xy = [](esp_lcd_panel_t*, bool) { return ESP_OK; };
    }

    static LandscapePanel* From(esp_lcd_panel_t* p) {
        return static_cast<LandscapePanel*>(p->user_data);
    }

    static esp_err_t Draw(esp_lcd_panel_t* p, int x1, int y1, int x2, int y2, const void* data) {
        auto* self = From(p);
        const int w = x2 - x1, h = y2 - y1;
        // The panel takes multiples of four across, which is down the screen
        // here. LVGL's areas are rounded to that; the single white lines the
        // display starts with are not, and are not needed.
        if (w <= 0 || h <= 0 || y1 % 4 != 0 || h % 4 != 0)
            return ESP_OK;
        if (static_cast<size_t>(w) * h > self->max_pixels_)
            return ESP_ERR_INVALID_SIZE;
        // Screen (x, y) is the panel's (width - 1 - y, x).
        const auto* src = static_cast<const uint16_t*>(data);
        for (int y = 0; y < h; ++y) {
            uint16_t* out = self->strip_ + (h - 1 - y);
            for (int x = 0; x < w; ++x, out += h)
                *out = *src++;
        }
        return esp_lcd_panel_draw_bitmap(self->panel_, DISPLAY_HEIGHT - y2, x1, DISPLAY_HEIGHT - y1,
                                         x2, self->strip_);
    }
};

// ---- ST77922 init commands ----
static const st77922_lcd_init_cmd_t lcd_init_cmds[] = {
    {0xF1, (uint8_t[]){0x00}, 1, 0},
    {0x60, (uint8_t[]){0x00, 0x00, 0x00}, 3, 0},
    {0x65, (uint8_t[]){0x80}, 1, 0},
    {0x79, (uint8_t[]){0x06}, 1, 0},
    {0x7B, (uint8_t[]){0x00, 0x08, 0x08}, 3, 0},
    {0x80, (uint8_t[]){0x55, 0x62, 0x2F, 0x17, 0xF0, 0x52, 0x70, 0xD2, 0x52, 0x62, 0xEA}, 11, 0},
    {0x81, (uint8_t[]){0x26, 0x52, 0x72, 0x27}, 4, 0},
    {0x84, (uint8_t[]){0x92, 0x25}, 2, 0},
    {0x87, (uint8_t[]){0x10, 0x10, 0x58, 0x00, 0x02, 0x3A}, 6, 0},
    {0x88,
     (uint8_t[]){0x00, 0x00, 0x2C, 0x10, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00,
                 0x06},
     15, 0},
    {0x89, (uint8_t[]){0x00, 0x00, 0x00}, 3, 0},
    {0x8A, (uint8_t[]){0x13, 0x00, 0x2C, 0x00, 0x00, 0x2C, 0x10, 0x10, 0x00, 0x3E, 0x19}, 11, 0},
    {0x8B, (uint8_t[]){0x15, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x97, 0x8E}, 9, 0},
    {0x8C,
     (uint8_t[]){0x1D, 0xB1, 0xB1, 0x44, 0x96, 0x2C, 0x10, 0x50, 0x0F, 0x01, 0xC5, 0x12, 0x09}, 13,
     0},
    {0x8D, (uint8_t[]){0x0C}, 1, 0},
    {0x8E, (uint8_t[]){0x33, 0x01, 0x0C, 0x13, 0x01, 0x01}, 6, 0},
    {0xB3, (uint8_t[]){0x00, 0x30}, 2, 0},
    {0xF1, (uint8_t[]){0x00}, 1, 0},
    {0x71, (uint8_t[]){0xD0}, 1, 0},
    {0x66, (uint8_t[]){0x02, 0x3F}, 2, 0},
    {0xBE, (uint8_t[]){0x26, 0x00, 0x9D}, 3, 0},
    {0x70, (uint8_t[]){0x01, 0xA0, 0x11, 0x40, 0xE0, 0x00, 0x11, 0x69, 0x11, 0x00, 0x00, 0x1A}, 12,
     0},
    {0x90, (uint8_t[]){0x04, 0x04, 0x55, 0x74, 0x00, 0x40, 0x43, 0x27, 0x27}, 9, 0},
    {0x91, (uint8_t[]){0x04, 0x04, 0x55, 0x75, 0x00, 0x40, 0x42, 0x27, 0x27}, 9, 0},
    {0x92, (uint8_t[]){0x04, 0x44, 0x55, 0xC0, 0x06, 0x00, 0x07, 0x05, 0x90, 0x27}, 10, 0},
    {0x93, (uint8_t[]){0x04, 0x43, 0x11, 0x00, 0x00, 0x00, 0x00, 0x05, 0x90, 0x27}, 10, 0},
    {0x94, (uint8_t[]){0x00, 0x00, 0x00, 0x00, 0x00, 0x00}, 6, 0},
    {0x95, (uint8_t[]){0x96, 0x16, 0x00, 0x00, 0xFF}, 5, 0},
    {0x96, (uint8_t[]){0x44, 0x53, 0x03, 0x12, 0x23, 0x24, 0x06, 0x05, 0x94, 0x27, 0x00, 0x44}, 12,
     0},
    {0x97, (uint8_t[]){0x44, 0x53, 0x47, 0x56, 0x20, 0x20, 0x02, 0x01, 0x94, 0x27, 0x00, 0x44}, 12,
     0},
    {0xBA, (uint8_t[]){0x55, 0x94, 0x2D, 0x94, 0x27}, 5, 0},
    {0x9A, (uint8_t[]){0x40, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00}, 7, 0},
    {0x9B, (uint8_t[]){0x00, 0x00, 0x06, 0x00, 0x00, 0x00, 0x00}, 7, 0},
    {0x9C,
     (uint8_t[]){0x5C, 0x12, 0x00, 0x00, 0x10, 0x12, 0x00, 0x00, 0x10, 0x02, 0x00, 0x00, 0x00}, 13,
     0},
    {0x9D, (uint8_t[]){0x8A, 0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01}, 8, 0},
    {0x9E, (uint8_t[]){0x51, 0x00, 0x00, 0x00, 0x80, 0x1E, 0x01}, 7, 0},
    {0xB4, (uint8_t[]){0x1D, 0x1C, 0x1E, 0x0B, 0x14, 0x02, 0x13, 0x09, 0x1E, 0x00, 0x1E, 0x10}, 12,
     0},
    {0xB5, (uint8_t[]){0x1D, 0x1C, 0x1E, 0x0A, 0x15, 0x03, 0x11, 0x08, 0x1E, 0x01, 0x1E, 0x12}, 12,
     0},
    {0xB6, (uint8_t[]){0x77, 0x77, 0x00, 0x0A, 0xFF, 0x0A, 0xFF}, 7, 0},
    {0x86,
     (uint8_t[]){0xCD, 0x04, 0xB1, 0x02, 0x58, 0x12, 0x58, 0x0C, 0x13, 0x01, 0xA5, 0x00, 0xA5,
                 0xA5},
     14, 0},
    {0xB7,
     (uint8_t[]){0x07, 0x0A, 0x0E, 0x06, 0x05, 0x03, 0x2B, 0x03, 0x03, 0x42, 0x07, 0x10, 0x10, 0x2E,
                 0x3F, 0x0D},
     16, 0},
    {0xB8,
     (uint8_t[]){0x07, 0x0A, 0x0D, 0x05, 0x05, 0x02, 0x2B, 0x02, 0x03, 0x42, 0x06, 0x10, 0x0F, 0x2E,
                 0x3F, 0x0D},
     16, 0},
    {0xB9, (uint8_t[]){0x23, 0x23}, 2, 0},
    {0xBF, (uint8_t[]){0x10, 0x14, 0x14, 0x0B, 0x0B, 0x0B}, 6, 0},
    {0xF2, (uint8_t[]){0x00}, 1, 0},
    {0x73, (uint8_t[]){0x04, 0xDA, 0x12, 0x54, 0x47}, 5, 0},
    {0x77, (uint8_t[]){0x6B, 0x5B, 0xFD, 0xC3, 0xC5}, 5, 0},
    {0x7A, (uint8_t[]){0x15, 0x27}, 2, 0},
    {0x7B, (uint8_t[]){0x04, 0x57}, 2, 0},
    {0x7E, (uint8_t[]){0x01, 0x0E}, 2, 0},
    {0xBF, (uint8_t[]){0x36}, 1, 0},
    {0xE3, (uint8_t[]){0x40, 0x40}, 2, 0},
    {0xF0, (uint8_t[]){0x00}, 1, 0},
    {0xD0, (uint8_t[]){0x00}, 1, 0},
    {0x2A, (uint8_t[]){0x00, 0x00, 0x01, 0x3F}, 4, 0},
    {0x2B, (uint8_t[]){0x00, 0x00, 0x01, 0xDF}, 4, 0},
    {0x21, (uint8_t[]){0x00}, 0, 0},
    {0x11, (uint8_t[]){0x00}, 0, 120},
    {0x29, (uint8_t[]){0x00}, 0, 0},
    {0x2C, (uint8_t[]){0x00}, 0, 0},
    {0x3A, (uint8_t[]){0x01}, 1, 0},
    {0x36, (uint8_t[]){0x00}, 1, 0},
    {0x35, (uint8_t[]){0x01}, 1, 20},
};

// The touch controller inside the ST77922.
class TouchDriver {
public:
    bool Init(i2c_master_bus_handle_t bus) {
        gpio_config_t rst_cfg = {.pin_bit_mask = 1ULL << TOUCH_RST_PIN, .mode = GPIO_MODE_OUTPUT};
        gpio_config(&rst_cfg);
        gpio_set_level(TOUCH_RST_PIN, 0);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_set_level(TOUCH_RST_PIN, 1);
        vTaskDelay(pdMS_TO_TICKS(100));

        i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = TOUCH_I2C_ADDR,
            .scl_speed_hz = 400000,
        };
        if (i2c_master_bus_add_device(bus, &cfg, &dev_) != ESP_OK)
            return false;
        uint8_t points = 0;
        if (ReadRegister(kRegMaxTouches, &points, 1) != ESP_OK)
            return false;
        max_points_ = std::clamp<int>(points, 1, kMaxPoints);
        ESP_LOGI(TAG, "Touch panel, %d points", max_points_);
        return true;
    }

    bool Read(bool& touched, uint16_t& x, uint16_t& y) {
        touched = false;
        x = y = 0;
        uint8_t info;
        if (ReadRegister(kRegInfo, &info, 1) != ESP_OK)
            return false;
        if ((info & 0x08) == 0)
            return true;  // No new coordinates
        // All the points at once: this is what empties the panel's buffer.
        uint8_t buf[kPointBytes * kMaxPoints];
        if (ReadRegister(kRegPoint0, buf, kPointBytes * max_points_) != ESP_OK)
            return false;
        for (int i = 0; i < max_points_; ++i) {
            const uint8_t* p = buf + i * kPointBytes;
            if ((p[0] & 0x80) == 0)
                continue;
            const uint16_t px = ((p[0] & 0x3F) << 8) | p[1];
            const uint16_t py = ((p[2] & 0x3F) << 8) | p[3];
            if (px >= DISPLAY_HEIGHT || py >= DISPLAY_WIDTH)
                continue;
            touched = true;
            x = px;
            y = py;
            break;
        }
        return true;
    }

private:
    static constexpr uint16_t kRegMaxTouches = 0x0009;
    static constexpr uint16_t kRegInfo = 0x0010;
    static constexpr uint16_t kRegPoint0 = 0x0014;
    static constexpr int kPointBytes = 7;
    static constexpr int kMaxPoints = 5;

    i2c_master_dev_handle_t dev_ = nullptr;
    int max_points_ = 1;

    esp_err_t ReadRegister(uint16_t reg, uint8_t* data, size_t size) {
        const uint8_t address[2] = {static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg)};
        return i2c_master_transmit_receive(dev_, address, sizeof(address), data, size, 50);
    }
};

class LCDWikiES3C35P_Board : public LcdwikiAppBoard {
private:
    TouchDriver touch_;
    // Upright, as the panel is; else landscape. Chosen in Settings, saved in
    // NVS "display", and used from the next start.
    bool portrait_ = false;

    // The panel takes areas that start and end on a multiple of four pixels
    // across, which is down the screen when it is turned.
    static void RoundLandscapeArea(lv_event_t* e) {
        auto* area = static_cast<lv_area_t*>(lv_event_get_param(e));
        area->y1 = area->y1 & ~3;
        area->y2 = area->y2 | 3;
    }
    static void RoundPortraitArea(lv_event_t* e) {
        auto* area = static_cast<lv_area_t*>(lv_event_get_param(e));
        area->x1 = area->x1 & ~3;
        area->x2 = area->x2 | 3;
    }

    void TouchToScreen(uint16_t raw_x, uint16_t raw_y, int& sx, int& sy) override {
        if (portrait_) {
            sx = raw_x;
            sy = raw_y;
        } else {
            LcdwikiAppBoard::TouchToScreen(raw_x, raw_y, sx, sy);
        }
    }

    void AddSettingsHooks(apps::SettingsHooks& hooks) override {
        hooks.portrait = [this]() { return portrait_; };
        hooks.set_portrait = [](bool portrait) {
            Settings("display", true).SetInt("portrait", portrait ? 1 : 0);
            // Every screen is built for its size: start again.
            Application::GetInstance().Schedule([]() { Application::GetInstance().Reboot(); });
        };
    }

    bool InitializeTouchPanel() override { return touch_.Init(codec_i2c_bus_); }

    bool ReadTouchPanel(bool& touched, uint16_t& x, uint16_t& y) override {
        return touch_.Read(touched, x, y);
    }

    void InitializeQspiBus() {
        ESP_LOGI(TAG, "Initialize QSPI bus");
        spi_bus_config_t buscfg = {};
        buscfg.sclk_io_num = DISPLAY_CLK_PIN;
        buscfg.data0_io_num = DISPLAY_DATA0_PIN;
        buscfg.data1_io_num = DISPLAY_DATA1_PIN;
        buscfg.data2_io_num = DISPLAY_DATA2_PIN;
        buscfg.data3_io_num = DISPLAY_DATA3_PIN;
        buscfg.max_transfer_sz = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(uint16_t);
        ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO));
    }

    void InitializeLcdDisplay() override {
        InitializeQspiBus();
        esp_lcd_panel_io_handle_t panel_io = nullptr;
        esp_lcd_panel_handle_t panel = nullptr;

        ESP_LOGI(TAG, "Install QSPI panel IO");
        esp_lcd_panel_io_spi_config_t io_config = {};
        io_config.cs_gpio_num = DISPLAY_CS_PIN;
        io_config.dc_gpio_num = GPIO_NUM_NC;
        io_config.spi_mode = 0;
        io_config.pclk_hz = 80 * 1000 * 1000;
        io_config.trans_queue_depth = 10;
        io_config.lcd_cmd_bits = 32;
        io_config.lcd_param_bits = 8;
        io_config.flags.quad_mode = true;
        ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &io_config, &panel_io));

        ESP_LOGI(TAG, "Install ST77922 LCD driver");
        st77922_vendor_config_t vendor_config = {
            .init_cmds = lcd_init_cmds,
            .init_cmds_size = sizeof(lcd_init_cmds) / sizeof(st77922_lcd_init_cmd_t),
            .flags = {.use_qspi_interface = 1},
        };
        esp_lcd_panel_dev_config_t panel_config = {};
        panel_config.reset_gpio_num = DISPLAY_RST_PIN;
        panel_config.rgb_ele_order = DISPLAY_RGB_ORDER;
        panel_config.bits_per_pixel = 16;
        panel_config.vendor_config = (void*)&vendor_config;

        ESP_ERROR_CHECK(esp_lcd_new_panel_st77922(panel_io, &panel_config, &panel));
        ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
        ESP_ERROR_CHECK(esp_lcd_panel_invert_color(panel, DISPLAY_INVERT_COLOR));
        ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

        portrait_ = Settings("display").GetInt("portrait", 0) != 0;
        ESP_LOGI(TAG, "Screen: %s", portrait_ ? "portrait" : "landscape");
        const int width = portrait_ ? DISPLAY_HEIGHT : DISPLAY_WIDTH;
        const int height = portrait_ ? DISPLAY_WIDTH : DISPLAY_HEIGHT;
        // SpiLcdDisplay draws in strips of 20 lines.
        if (!portrait_)
            panel = LandscapePanel::Create(panel, DISPLAY_WIDTH * 20);
        panel_ = panel;
        display_ =
            new EyeDisplay(panel_io, panel, width, height, DISPLAY_OFFSET_X, DISPLAY_OFFSET_Y,
                           DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
        DisplayLockGuard lock(display_);
        lv_display_add_event_cb(lv_display_get_default(),
                                portrait_ ? RoundPortraitArea : RoundLandscapeArea,
                                LV_EVENT_INVALIDATE_AREA, nullptr);
    }

    void InitializeTools() {
        auto& mcp_server = McpServer::GetInstance();
        mcp_server.AddTool("self.system.reconfigure_wifi",
                           "End this conversation and enter WiFi configuration mode.\n"
                           "**CAUTION** You must ask the user to confirm this action.",
                           PropertyList(), [this](const PropertyList& properties) {
                               EnterWifiConfigMode();
                               return true;
                           });
    }

public:
    LCDWikiES3C35P_Board() {
        InitializeBoard();
        InitializeTools();
    }
};

DECLARE_BOARD(LCDWikiES3C35P_Board);
