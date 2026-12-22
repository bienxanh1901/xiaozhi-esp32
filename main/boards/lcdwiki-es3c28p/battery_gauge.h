#ifndef LCDWIKI_ES3C28P_BATTERY_GAUGE_H_
#define LCDWIKI_ES3C28P_BATTERY_GAUGE_H_

#include <cstdint>

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_oneshot.h>

// Battery level and charging state from the battery voltage alone. The
// TP4054's charge status is not wired, so charging is taken from the USB host
// connection, or from the jump in voltage a charger causes when plugged in or
// out, or from a slow steady rise. While charging the voltage reads higher
// than the battery holds, so that offset (learned from the jump) is taken off
// before the level is worked out. The shown level only moves one way for the
// state it is in, a step at a time.
//
// Sample() must be called once a second, always from the same task.
class BatteryGauge {
public:
    BatteryGauge(adc_unit_t unit, adc_channel_t channel, float divider);

    void Sample();

    int level() const { return level_; }
    bool charging() const { return charging_; }
    int millivolts() const { return ema_mv_ < 0 ? 0 : static_cast<int>(ema_mv_); }
    int charge_offset_mv() const { return charge_offset_mv_; }
    bool usb_host() const { return usb_host_; }

private:
    static constexpr int kStepWindow = 30;   // seconds, for plug jumps
    static constexpr int kTrendWindow = 30;  // 10 s slots, five minutes
    static constexpr int kStepMv = 90;       // a charger plugged or pulled
    static constexpr int kTrendUpMv = 40;    // a steady rise over the window
    static constexpr int kTrendDownMv = 25;

    adc_oneshot_unit_handle_t adc_ = nullptr;
    adc_cali_handle_t cali_ = nullptr;
    adc_channel_t channel_;
    float divider_;

    float ema_mv_ = -1;
    int step_ring_[kStepWindow] = {};
    int trend_ring_[kTrendWindow] = {};
    int seconds_ = 0;
    int trend_count_ = 0;
    int rise_mv_ = 1000;  // over the last five minutes; large until known

    bool usb_host_ = false;
    bool charging_ = false;
    int charge_offset_mv_ = 200;  // until a jump is seen
    int learn_from_mv_ = 0;
    int learn_in_ = 0;
    int level_ = -1;
    int seconds_since_step_ = 0;  // the shown level moves one step at a time
    int seconds_full_ = 0;        // charging at the charger's top voltage

    int ReadMillivolts();
    void SetCharging(bool charging, int before_mv);
    static int LevelFor(int millivolts);
};

#endif  // LCDWIKI_ES3C28P_BATTERY_GAUGE_H_
