// app_board.h uses the pins and the tag.
#include "config.h"
#define TAG "LcdwikiEs3c28p"

#include "app_board.h"

#include <driver/spi_common.h>
#include <esp_lcd_ili9341.h>
#include <esp_lcd_panel_io.h>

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

    bool Read(bool& touched, uint16_t& x, uint16_t& y) {
        touched = false;
        x = y = 0;
        if (!dev_)
            return false;

        uint8_t reg = 0x02;
        uint8_t buf[5];
        if (i2c_master_transmit_receive(dev_, &reg, 1, buf, sizeof(buf), 50) != ESP_OK)
            return false;

        uint8_t points = buf[0] & 0x0F;
        if (points == 0)
            return true;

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

class LcdwikiEs3c28pBoard : public LcdwikiAppBoard {
private:
    TouchDriver touch_;

    bool InitializeTouchPanel() override {
        // The ES3N28P variant has no touch panel.
        return i2c_master_probe(codec_i2c_bus_, TOUCH_I2C_ADDR, 100) == ESP_OK &&
               touch_.Init(codec_i2c_bus_, TOUCH_I2C_ADDR);
    }

    bool ReadTouchPanel(bool& touched, uint16_t& x, uint16_t& y) override {
        return touch_.Read(touched, x, y);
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

    void InitializeLcdDisplay() override {
        InitializeSpi();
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
        display_ =
            new EyeDisplay(panel_io, panel, DISPLAY_WIDTH, DISPLAY_HEIGHT, DISPLAY_OFFSET_X,
                           DISPLAY_OFFSET_Y, DISPLAY_MIRROR_X, DISPLAY_MIRROR_Y, DISPLAY_SWAP_XY);
    }

public:
    LcdwikiEs3c28pBoard() { InitializeBoard(); }
};

DECLARE_BOARD(LcdwikiEs3c28pBoard);
