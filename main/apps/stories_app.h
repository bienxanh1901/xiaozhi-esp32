#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <lvgl.h>

#include "story_logic.h"

namespace apps {

/**
 * The Stories app: pick a fairy tale from the story library by touch. Shelves
 * (favorites, well known ones, legends, English, then by first letter), the
 * stories of a shelf, and a page for the story playing with a sleep timer.
 *
 * Stories stream from the library server through Application::PlayMusic(), so
 * the first one waits for WiFi. The chatbot stays on: a wake word ends the
 * story. Everything runs in the LVGL context.
 */
class StoriesApp {
public:
    explicit StoriesApp(std::function<void()> on_exit);

    lv_obj_t* screen() const { return screen_; }
    void OnShow();
    // On the launcher's tick, while the app is open.
    void Tick();
    // Leaving the app stops the story.
    void OnHide();
    // A story is playing here, or the next one is about to follow.
    bool Telling() const { return teller_.Telling(); }

private:
    enum class Page { kShelves, kList, kPlayer };

    std::function<void()> on_exit_;
    std::vector<stories::Shelf> shelves_;  // Built when first opened
    stories::Favorites favorites_;
    stories::Teller teller_;
    Page page_ = Page::kShelves;
    std::vector<int> open_stories_;  // The shelf in the list
    std::string open_name_;
    bool open_favorites_ = false;

    lv_obj_t* screen_ = nullptr;
    lv_obj_t* back_icon_ = nullptr;
    lv_obj_t* title_button_ = nullptr;  // Opens the player while a story plays
    lv_obj_t* title_label_ = nullptr;
    lv_obj_t* shelves_page_ = nullptr;
    lv_obj_t* list_page_ = nullptr;
    lv_obj_t* empty_label_ = nullptr;
    lv_obj_t* player_page_ = nullptr;
    lv_obj_t* story_label_ = nullptr;
    lv_obj_t* status_label_ = nullptr;
    lv_obj_t* timer_label_ = nullptr;
    lv_obj_t* favorite_icon_ = nullptr;
    lv_obj_t* play_icon_ = nullptr;
    // What the labels show: each set redraws, so only on a change.
    std::string shown_title_;
    std::string shown_status_;
    std::string shown_timer_;
    int shown_story_ = -1;
    int64_t volume_until_ms_ = 0;  // The status line shows the volume until then

    void BuildShelvesPage();
    void BuildPlayerPage();
    void AddShelfTile(const char* icon, const std::string& name, uint32_t color, int w, int h,
                      std::function<void()> on_click);
    void ShowPage(Page page);
    void OpenShelf(const std::string& name, std::vector<int> stories, bool favorites);
    void OpenFavorites();
    void FillList();
    void Back();
    void PlayFromList(int position);
    void Skip(int step);
    void TogglePlay();
    void Stop();
    void ToggleFavorite();
    void NextTimer();
    void ChangeVolume(int delta);
    // Shows the current state; only what changed is redrawn.
    void Refresh();
    std::string StatusText(int64_t now_ms) const;
};

}  // namespace apps
