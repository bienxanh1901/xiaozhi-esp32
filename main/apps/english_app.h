#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <lvgl.h>

#include "english_progress.h"

namespace apps {

class EnglishView;

/**
 * The English app for children: topics such as colors, numbers, animals, food
 * and vehicles, in a scrolling menu. Each topic opens word cards (picture, English word, Vietnamese
 * meaning) and games. The words and game rules live in english_words.*.
 * The app remembers words answered wrong, to ask them more often, each topic's
 * stars and the days in a row a round was finished (english_progress.*, NVS
 * "english").
 * A topic's screens are built when opened and freed when closed.
 * Everything runs in the LVGL context.
 */
class EnglishApp {
public:
    // `on_talk` opens the chatbot to practise speaking. `sd_dir` is where the
    // SD card is mounted (empty without one): pictures and clips the assets do
    // not have are looked for in its english/ folder.
    EnglishApp(std::function<void()> on_exit, std::function<void()> on_talk,
               const std::string& sd_dir);
    ~EnglishApp();

    lv_obj_t* screen() const { return screen_; }
    // Called when the app closes: closes the open topic.
    void OnHide();

private:
    std::function<void()> on_exit_;
    std::function<void()> on_talk_;
    lv_obj_t* screen_ = nullptr;
    lv_obj_t* menu_ = nullptr;
    std::unique_ptr<EnglishView> view_;
    std::vector<lv_image_dsc_t> covers_;  // Menu tile pictures, one per topic

    struct Stars {
        lv_obj_t* earned = nullptr;
        lv_obj_t* missing = nullptr;
    };
    std::vector<Stars> stars_;  // On the menu tiles, one per topic
    lv_obj_t* streak_label_ = nullptr;
    english::Progress progress_;
    bool day_pending_ = false;  // A round finished before the date was known

    void BuildMenu();
    void RefreshMenu();
    void SaveProgress();
    // Counts today, or the first day the clock knows after a round.
    void MarkStudied();
    void OpenTopic(int topic);
    void CloseView();
};

}  // namespace apps
