#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>
#include <driver/spi_master.h>

#define AUDIO_INPUT_SAMPLE_RATE 24000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

#define AUDIO_I2S_GPIO_MCLK GPIO_NUM_17
#define AUDIO_I2S_GPIO_WS GPIO_NUM_21
#define AUDIO_I2S_GPIO_BCLK GPIO_NUM_18
#define AUDIO_I2S_GPIO_DIN GPIO_NUM_16
#define AUDIO_I2S_GPIO_DOUT GPIO_NUM_15

#define AUDIO_CODEC_PA_PIN      GPIO_NUM_1
#define AUDIO_CODEC_I2C_NUM     I2C_NUM_0
#define AUDIO_CODEC_I2C_SDA_PIN GPIO_NUM_38
#define AUDIO_CODEC_I2C_SCL_PIN GPIO_NUM_39
#define AUDIO_CODEC_ES8311_ADDR ES8311_CODEC_DEFAULT_ADDR

#define BUILTIN_LED_GPIO        GPIO_NUM_40
#define BOOT_BUTTON_GPIO        GPIO_NUM_0
#define VOLUME_UP_BUTTON_GPIO   GPIO_NUM_NC
#define VOLUME_DOWN_BUTTON_GPIO GPIO_NUM_NC

#define DISPLAY_CS_PIN      GPIO_NUM_10
#define DISPLAY_CLK_PIN     GPIO_NUM_12
#define DISPLAY_DATA0_PIN   GPIO_NUM_11
#define DISPLAY_DATA1_PIN   GPIO_NUM_13
#define DISPLAY_DATA2_PIN   GPIO_NUM_14
#define DISPLAY_DATA3_PIN   GPIO_NUM_9

#define DISPLAY_RST_PIN         GPIO_NUM_NC
#define DISPLAY_BACKLIGHT_PIN   GPIO_NUM_41
#define DISPLAY_BACKLIGHT_OUTPUT_INVERT false

// Landscape. The panel is portrait, 320x480; the board turns the picture,
// unless Settings chose portrait: then width and height change places.
#define DISPLAY_WIDTH   480
#define DISPLAY_HEIGHT  320
#define DISPLAY_MIRROR_X        false
#define DISPLAY_MIRROR_Y        false
#define DISPLAY_SWAP_XY         false
#define DISPLAY_RGB_ORDER       LCD_RGB_ELEMENT_ORDER_BGR
// The panel shows true colors with its inversion on, as its init commands set it.
#define DISPLAY_INVERT_COLOR    true

#define DISPLAY_OFFSET_X        0
#define DISPLAY_OFFSET_Y        0

#define TOUCH_RST_PIN           GPIO_NUM_48
#define TOUCH_INT_PIN           GPIO_NUM_47  // Not an RTC pin: cannot wake a deep sleep
#define TOUCH_I2C_ADDR          0x55
// Map the panel's portrait touch coordinates onto the landscape screen.
#define TOUCH_SWAP_XY           true
#define TOUCH_MIRROR_X          false
#define TOUCH_MIRROR_Y          true

#define BATTERY_ADC_CHANNEL     ADC_CHANNEL_7  // GPIO8

// MicroSD (SDMMC, 4-bit)
#define SD_MOUNT_POINT          "/sdcard"
#define SD_CLK_PIN              GPIO_NUM_5
#define SD_CMD_PIN              GPIO_NUM_4
#define SD_D0_PIN               GPIO_NUM_6
#define SD_D1_PIN               GPIO_NUM_7
#define SD_D2_PIN               GPIO_NUM_2
#define SD_D3_PIN               GPIO_NUM_3

// On-screen talk button, bottom-right corner (pixels)
#define TALK_BUTTON_SIZE        72
#define TALK_BUTTON_MARGIN      16

#endif // _BOARD_CONFIG_H_
