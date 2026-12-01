#include "battery_gauge.h"

#include <algorithm>
#include <iterator>

#include <driver/usb_serial_jtag.h>
#include <esp_log.h>

#include "settings.h"

#define TAG "BatteryGauge"

namespace {

// Resting voltage of a single LiPo cell against its charge.
struct Point {
    int mv;
    int level;
};
constexpr Point kCurve[] = {
    {4150, 100}, {4050, 90}, {3970, 80}, {3900, 70}, {3840, 60}, {3790, 50},
    {3750, 40},  {3710, 30}, {3660, 20}, {3580, 10}, {3400, 0},
};

constexpr int kFullMv = 4170;          // the charger holds the cell here at the end
constexpr int kFullSeconds = 20 * 60;  // that long there and it is full
constexpr int kLearnSeconds = 20;      // the jump has settled by then
constexpr int kMinOffsetMv = 30;
constexpr int kMaxOffsetMv = 300;

}  // namespace

BatteryGauge::BatteryGauge(adc_unit_t unit, adc_channel_t channel, float divider)
    : channel_(channel), divider_(divider) {
    adc_oneshot_unit_init_cfg_t unit_cfg = {};
    unit_cfg.unit_id = unit;
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc_));
    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.atten = ADC_ATTEN_DB_12;
    chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_, channel_, &chan_cfg));
    adc_cali_curve_fitting_config_t cali_cfg = {};
    cali_cfg.unit_id = unit;
    cali_cfg.chan = channel;
    cali_cfg.atten = ADC_ATTEN_DB_12;
    cali_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &cali_) != ESP_OK) {
        ESP_LOGW(TAG, "No ADC calibration; levels are rough");
        cali_ = nullptr;
    }
    // The offset learned on an earlier run, so a restart does not lose it.
    Settings settings("battery");
    const int saved = settings.GetInt("chg_offset", 0);
    if (saved >= kMinOffsetMv && saved <= kMaxOffsetMv)
        charge_offset_mv_ = saved;
    ESP_LOGI(TAG, "Charge offset %d mV%s", charge_offset_mv_, saved ? " (saved)" : "");
}

// Sixteen reads; the middle eight are averaged so one spike does nothing.
int BatteryGauge::ReadMillivolts() {
    constexpr int kReads = 16;
    int values[kReads];
    int count = 0;
    for (int i = 0; i < kReads; ++i) {
        int raw = 0;
        if (adc_oneshot_read(adc_, channel_, &raw) != ESP_OK)
            continue;
        int mv = raw * 3100 / 4095;
        if (cali_ != nullptr)
            adc_cali_raw_to_voltage(cali_, raw, &mv);
        values[count++] = mv;
    }
    if (count == 0)
        return -1;
    std::sort(values, values + count);
    int sum = 0, used = 0;
    for (int i = count / 4; i < count - count / 4; ++i, ++used)
        sum += values[i];
    return static_cast<int>(sum / used * divider_);
}

int BatteryGauge::LevelFor(int mv) {
    constexpr int n = sizeof(kCurve) / sizeof(kCurve[0]);
    if (mv >= kCurve[0].mv)
        return 100;
    for (int i = 1; i < n; ++i) {
        if (mv >= kCurve[i].mv) {
            const Point& hi = kCurve[i - 1];
            const Point& lo = kCurve[i];
            return lo.level + (mv - lo.mv) * (hi.level - lo.level) / (hi.mv - lo.mv);
        }
    }
    return 0;
}

void BatteryGauge::SetCharging(bool charging, int before_mv) {
    if (charging == charging_)
        return;
    charging_ = charging;
    learn_from_mv_ = before_mv;
    learn_in_ = kLearnSeconds;
    seconds_full_ = 0;
    ESP_LOGI(TAG, "%s (%d mV, usb host %d)", charging ? "Charger in" : "Charger out", millivolts(),
             usb_host_);
}

void BatteryGauge::Sample() {
    const int mv = ReadMillivolts();
    if (mv < 0)
        return;
    if (ema_mv_ < 0) {
        ema_mv_ = mv;
        std::fill(std::begin(step_ring_), std::end(step_ring_), mv);
    } else {
        ema_mv_ += 0.15f * (mv - ema_mv_);
    }
    const int now = static_cast<int>(ema_mv_);
    ++seconds_;

    // The last half minute, oldest to newest, for jumps.
    step_ring_[seconds_ % kStepWindow] = now;
    const auto [lowest, highest] =
        std::minmax_element(std::begin(step_ring_), std::end(step_ring_));

    const bool usb_host = usb_serial_jtag_is_connected();
    if (usb_host != usb_host_ || seconds_ == 1) {
        usb_host_ = usb_host;
        // Connected to a computer: certainly on USB power, and most likely
        // unplugged when that ends. A wall charger has no host, and the
        // voltage rules below find it.
        if (usb_host) {
            SetCharging(true, *lowest);
        } else if (seconds_ > 1) {
            SetCharging(false, *highest);
        }
    }
    if (!charging_ && now - *lowest >= kStepMv) {
        SetCharging(true, *lowest);
    } else if (charging_ && !usb_host_ && *highest - now >= kStepMv) {
        SetCharging(false, *highest);
    }

    // Every ten seconds, against five minutes ago: a wall charger plugged in
    // before power on shows as a slow rise, the end of charging as a fall.
    if (seconds_ % 10 == 0) {
        int& slot = trend_ring_[(seconds_ / 10) % kTrendWindow];
        const int then = slot;
        slot = now;
        if (++trend_count_ > kTrendWindow && !usb_host_) {
            if (!charging_ && now - then >= kTrendUpMv)
                SetCharging(true, then);
            else if (charging_ && then - now >= kTrendDownMv)
                SetCharging(false, then);
        }
    }

    // The size of the jump is how much charging lifts the reading.
    if (learn_in_ > 0 && --learn_in_ == 0) {
        const int jump = charging_ ? now - learn_from_mv_ : learn_from_mv_ - now;
        if (jump >= kMinOffsetMv && jump <= kMaxOffsetMv && jump != charge_offset_mv_) {
            charge_offset_mv_ = jump;
            Settings settings("battery", true);
            settings.SetInt("chg_offset", jump);
        }
        ESP_LOGI(TAG, "Jump %d mV, charge offset %d mV", jump, charge_offset_mv_);
    }

    int target = LevelFor(now - (charging_ ? charge_offset_mv_ : 0));
    if (charging_ && now >= kFullMv) {
        if (++seconds_full_ >= kFullSeconds)
            target = 100;
    } else {
        seconds_full_ = 0;
    }
    if (target > 100)
        target = 100;

    if (level_ < 0) {
        if (seconds_ >= 5)
            level_ = target;  // let the average settle first
        return;
    }
    // One step at a time, only up while charging and only down otherwise;
    // faster when far off.
    const int gap = target - level_;
    const int wait = (gap > 10 || gap < -10) ? 3 : 30;
    if (++seconds_since_step_ < wait)
        return;
    if ((charging_ && gap > 0) || (!charging_ && gap < 0)) {
        level_ += gap > 0 ? 1 : -1;
        seconds_since_step_ = 0;
    }
}
