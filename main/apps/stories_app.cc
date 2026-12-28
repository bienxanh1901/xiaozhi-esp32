#include "stories_app.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include <esp_log.h>
#include <esp_timer.h>

#include "application.h"
#include "board.h"
#include "language.h"
#include "material_symbols.h"
#include "music/music_library.h"
#include "settings.h"
#include "ui_helpers.h"

#define TAG "StoriesApp"

namespace apps {

namespace {

constexpr int kFamousStories = 20;  // The catalogue starts with the best known ones
constexpr int kTimerMinutes[] = {0, 15, 30, 60};
constexpr uint32_t kMutedText = 0xB0BEC5;
constexpr uint32_t kFavoriteColor = 0xFF5252;
constexpr uint32_t kLetterColors[] = {0x1565C0, 0x2E7D32, 0xEF6C00, 0x6A1B9A, 0x00838F, 0xC62828};
constexpr const char* kSettingsNamespace = "stories";
constexpr const char* kFavoritesKey = "favorites";

int64_t NowMs() { return esp_timer_get_time() / 1000; }

uint32_t StoryHash(int story) { return stories::Favorites::Hash(::story::At(story).file); }

void SetText(lv_obj_t* label, std::string& shown, const std::string& text) {
    if (shown == text)
        return;
    shown = text;
    lv_label_set_text(label, text.c_str());
}

void SetVisible(lv_obj_t* obj, bool visible) {
    if (visible)
        lv_obj_remove_flag(obj, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

// A page under the top bar.
lv_obj_t* MakePage(lv_obj_t* screen) {
    lv_obj_t* page = lv_obj_create(screen);
    PlainBox(page);
    lv_obj_set_style_bg_opa(page, LV_OPA_TRANSP, 0);
    lv_obj_set_pos(page, 0, kTopBar);
    lv_obj_set_size(page, lv_pct(100), LV_VER_RES - kTopBar);
    return page;
}

void MakeScrolling(lv_obj_t* page) {
    lv_obj_add_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(page, LV_DIR_VER);
}

}  // namespace

StoriesApp::StoriesApp(std::function<void()> on_exit) : on_exit_(std::move(on_exit)) {
    screen_ = MakeScreen();
    lv_obj_t* bar = MakeTopBar(screen_, MATERIAL_SYMBOLS_HOME, [this]() { Back(); });
    back_icon_ = lv_obj_get_child(lv_obj_get_child(bar, 0), 0);

    // The page's name; while a story plays, its title, which opens the player.
    title_button_ = lv_button_create(bar);
    lv_obj_set_size(title_button_, LV_HOR_RES - kTopBarTitleLeft + 4 - kRightReserve, kTopBar - 12);
    lv_obj_align(title_button_, LV_ALIGN_LEFT_MID, kTopBarTitleLeft - 4, 0);
    lv_obj_set_style_shadow_width(title_button_, 0, 0);
    lv_obj_set_style_radius(title_button_, 12, 0);
    lv_obj_set_style_pad_all(title_button_, 0, 0);
    lv_obj_set_style_bg_opa(title_button_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(title_button_, LV_OPA_COVER, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(title_button_, lv_color_hex(kAccent), LV_STATE_CHECKED);
    title_label_ = lv_label_create(title_button_);
    lv_obj_set_width(title_label_, lv_pct(92));
    lv_label_set_long_mode(title_label_, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_label_set_text(title_label_, "");
    lv_obj_center(title_label_);
    BindClick(title_button_, [this]() {
        if (teller_.Active())
            ShowPage(Page::kPlayer);
    });

    shelves_page_ = MakePage(screen_);
    MakeScrolling(shelves_page_);
    lv_obj_set_style_pad_all(shelves_page_, 8, 0);
    lv_obj_set_style_pad_gap(shelves_page_, 8, 0);
    lv_obj_set_flex_flow(shelves_page_, LV_FLEX_FLOW_ROW_WRAP);

    list_page_ = MakePage(screen_);
    MakeScrolling(list_page_);
    lv_obj_set_style_pad_all(list_page_, 4, 0);
    lv_obj_set_style_pad_row(list_page_, 2, 0);
    lv_obj_set_flex_flow(list_page_, LV_FLEX_FLOW_COLUMN);
    empty_label_ = lv_label_create(screen_);
    lv_obj_set_style_text_align(empty_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_label_set_text(empty_label_,
                      Tr("Chưa có truyện yêu thích.\nMở một truyện rồi\nchạm vào trái tim.",
                         "No favorite stories yet.\nOpen a story and\ntap the heart."));
    lv_obj_align(empty_label_, LV_ALIGN_CENTER, 0, kTopBar / 2);

    BuildPlayerPage();
    favorites_.Load(Settings(kSettingsNamespace).GetString(kFavoritesKey));
    ShowPage(Page::kShelves);
}

void StoriesApp::BuildShelvesPage() {
    std::vector<std::string> titles;
    titles.reserve(story::Count());
    for (size_t i = 0; i < story::Count(); ++i)
        titles.push_back(music::Normalize(story::At(i).title));
    shelves_ =
        stories::BuildShelves(titles, kFamousStories, static_cast<int>(story::FirstEnglish()));

    const int inner = LV_HOR_RES - 2 * 8;
    const int wide = (inner - 8) / 2, narrow = (inner - 4 * 8) / 5;
    AddShelfTile(MATERIAL_SYMBOLS_FAVORITE, Tr("Yêu thích", "Favorites"), 0xC2185B, wide, 52,
                 [this]() { OpenFavorites(); });
    int letters = 0;
    for (size_t i = 0; i < shelves_.size(); ++i) {
        using Kind = stories::Shelf::Kind;
        const auto& shelf = shelves_[i];
        std::string name;
        const auto open = [this, i](const std::string& title) {
            return [this, i, title]() { OpenShelf(title, shelves_[i].stories, false); };
        };
        switch (shelf.kind) {
            case Kind::kFamous:
                name = Tr("Nổi tiếng", "Famous");
                AddShelfTile(MATERIAL_SYMBOLS_STAR, name, 0xEF6C00, wide, 52, open(name));
                break;
            case Kind::kLegends:
                name = Tr("Sự tích", "Legends");
                AddShelfTile(MATERIAL_SYMBOLS_EXPLORE, name, 0x2E7D32, wide, 52, open(name));
                break;
            case Kind::kEnglish:
                name = Tr("Tiếng Anh", "English");
                AddShelfTile(MATERIAL_SYMBOLS_LANGUAGE, name, 0x1565C0, wide, 52, open(name));
                break;
            case Kind::kFavorites:
                break;
            case Kind::kLetter:
                name = std::string(1, shelf.letter);
                AddShelfTile(nullptr, name, kLetterColors[letters++ % std::size(kLetterColors)],
                             narrow, 48, open(Tr("Truyện ", "Stories ") + name));
                break;
        }
    }
}

void StoriesApp::AddShelfTile(const char* icon, const std::string& name, uint32_t color, int w,
                              int h, std::function<void()> on_click) {
    lv_obj_t* tile = lv_button_create(shelves_page_);
    lv_obj_set_size(tile, w, h);
    lv_obj_set_style_radius(tile, 14, 0);
    lv_obj_set_style_shadow_width(tile, 0, 0);
    lv_obj_set_style_pad_all(tile, 0, 0);
    lv_obj_set_style_bg_color(tile, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(tile, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_t* label = lv_label_create(tile);
    lv_obj_set_style_text_color(label, lv_color_white(), 0);
    lv_label_set_text(label, name.c_str());
    if (icon != nullptr) {
        lv_obj_align(MakeIconLabel(tile, icon), LV_ALIGN_LEFT_MID, 10, 0);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 48, 0);
    } else {
        lv_obj_center(label);
    }
    BindClick(tile, std::move(on_click));
}

void StoriesApp::BuildPlayerPage() {
    constexpr int kControls = 56;
    player_page_ = MakePage(screen_);

    story_label_ = lv_label_create(player_page_);
    lv_obj_set_size(story_label_, LV_HOR_RES - 24, 52);
    lv_label_set_long_mode(story_label_, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(story_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(story_label_, lv_color_white(), 0);
    lv_label_set_text(story_label_, "");
    lv_obj_align(story_label_, LV_ALIGN_TOP_MID, 0, 6);

    status_label_ = lv_label_create(player_page_);
    lv_obj_set_style_text_color(status_label_, lv_color_hex(kMutedText), 0);
    lv_label_set_text(status_label_, "");
    lv_obj_align(status_label_, LV_ALIGN_TOP_MID, 0, 58);

    // The sleep timer: a tap goes to the next choice.
    lv_obj_t* timer = lv_button_create(player_page_);
    lv_obj_set_size(timer, 236, 38);
    lv_obj_align(timer, LV_ALIGN_TOP_MID, 0, 86);
    lv_obj_set_style_radius(timer, 19, 0);
    lv_obj_set_style_shadow_width(timer, 0, 0);
    lv_obj_set_style_pad_all(timer, 0, 0);
    lv_obj_set_style_bg_color(timer, lv_color_hex(0x37474F), 0);
    timer_label_ = lv_label_create(timer);
    lv_label_set_text(timer_label_, "");
    lv_obj_center(timer_label_);
    BindClick(timer, [this]() { NextTimer(); });

    lv_obj_t* controls = lv_obj_create(player_page_);
    PlainBox(controls);
    lv_obj_set_size(controls, lv_pct(100), kControls);
    lv_obj_set_style_bg_color(controls, lv_color_hex(kSurface), 0);
    lv_obj_align(controls, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    const int w = 48, h = 44;
    favorite_icon_ = lv_obj_get_child(
        MakeIconButton(controls, MATERIAL_SYMBOLS_FAVORITE, w, h, [this]() { ToggleFavorite(); }),
        0);
    MakeIconButton(controls, MATERIAL_SYMBOLS_SKIP_PREVIOUS, w, h, [this]() { Skip(-1); });
    play_icon_ = lv_obj_get_child(
        MakeIconButton(controls, MATERIAL_SYMBOLS_PLAY_ARROW, w, h, [this]() { TogglePlay(); }), 0);
    MakeIconButton(controls, MATERIAL_SYMBOLS_SKIP_NEXT, w, h, [this]() { Skip(1); });
    MakeIconButton(controls, MATERIAL_SYMBOLS_VOLUME_DOWN, w, h, [this]() { ChangeVolume(-10); });
    MakeIconButton(controls, MATERIAL_SYMBOLS_VOLUME_UP, w, h, [this]() { ChangeVolume(10); });
}

void StoriesApp::OnShow() {
    if (shelves_.empty())
        BuildShelvesPage();
    Refresh();
}

void StoriesApp::OnHide() {
    if (teller_.Active())
        Stop();
}

void StoriesApp::Tick() {
    using stories::End;
    auto& app = Application::GetInstance();
    stories::Teller::Input in;
    in.now_ms = NowMs();
    in.online = app.IsNetworkReady();
    in.idle = app.IsReadyToPlay();
    in.playing = app.IsStoryPlaying();
    switch (app.LastPlaybackEnd()) {
        case Application::PlaybackEnd::kNone:
            in.end = End::kNone;
            break;
        case Application::PlaybackEnd::kCompleted:
            in.end = End::kCompleted;
            break;
        case Application::PlaybackEnd::kFailed:
            in.end = End::kFailed;
            break;
        case Application::PlaybackEnd::kStopped:
            in.end = End::kStopped;
            break;
    }
    switch (teller_.Step(in)) {
        case stories::Teller::Action::kPlay: {
            const auto& item = story::At(teller_.Current());
            ESP_LOGI(TAG, "Playing %s", item.title);
            app.PlayMusic(story::ResolveUrl(item), item.title, true);
            break;
        }
        case stories::Teller::Action::kStop:
            app.StopMusic();
            break;
        case stories::Teller::Action::kNone:
            break;
    }
    Refresh();
}

void StoriesApp::ShowPage(Page page) {
    page_ = page;
    SetVisible(shelves_page_, page == Page::kShelves);
    SetVisible(list_page_, page == Page::kList);
    SetVisible(empty_label_, page == Page::kList && open_stories_.empty());
    SetVisible(player_page_, page == Page::kPlayer);
    lv_label_set_text(back_icon_,
                      page == Page::kShelves ? MATERIAL_SYMBOLS_HOME : MATERIAL_SYMBOLS_ARROW_BACK);
    shown_story_ = -1;
    Refresh();
}

void StoriesApp::OpenShelf(const std::string& name, std::vector<int> stories, bool favorites) {
    open_name_ = name;
    open_stories_ = std::move(stories);
    open_favorites_ = favorites;
    FillList();
    ShowPage(Page::kList);
}

void StoriesApp::OpenFavorites() {
    std::vector<int> list;
    for (int i = 0; i < static_cast<int>(story::Count()); ++i) {
        if (favorites_.Contains(StoryHash(i)))
            list.push_back(i);
    }
    OpenShelf(Tr("Yêu thích", "Favorites"), std::move(list), true);
}

void StoriesApp::FillList() {
    lv_obj_clean(list_page_);
    for (int i = 0; i < static_cast<int>(open_stories_.size()); ++i) {
        lv_obj_t* row = lv_button_create(list_page_);
        lv_obj_set_size(row, lv_pct(100), 44);
        lv_obj_set_style_pad_ver(row, 0, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_set_style_radius(row, 8, 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(kSurface), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(kAccent), LV_STATE_CHECKED);
        lv_obj_t* name = lv_label_create(row);
        lv_obj_set_size(name, lv_pct(100),
                        lv_font_get_line_height(lv_obj_get_style_text_font(name, LV_PART_MAIN)));
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
        lv_label_set_text(name, story::At(open_stories_[i]).title);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, 0);
        BindClick(row, [this, i]() { PlayFromList(i); });
    }
    lv_obj_scroll_to_y(list_page_, 0, LV_ANIM_OFF);
}

void StoriesApp::Back() {
    switch (page_) {
        case Page::kShelves:
            on_exit_();
            break;
        case Page::kList:
            ShowPage(Page::kShelves);  // The story keeps playing
            break;
        case Page::kPlayer:
            // A heart may have changed the favorites meanwhile.
            if (open_favorites_)
                OpenFavorites();
            else
                ShowPage(Page::kList);
            break;
    }
}

void StoriesApp::PlayFromList(int position) {
    const int story = open_stories_[position];
    // The one already playing: just show it.
    if (!teller_.Active() || teller_.Current() != story) {
        Application::GetInstance().StopMusic();
        Application::GetInstance().RequestNetwork(false);
        teller_.Start(open_stories_, position, NowMs());
    }
    ShowPage(Page::kPlayer);
}

void StoriesApp::Skip(int step) {
    Application::GetInstance().StopMusic();
    Application::GetInstance().RequestNetwork(false);
    teller_.Skip(step, NowMs());
    Refresh();
}

void StoriesApp::TogglePlay() {
    if (teller_.Active()) {
        Stop();
        Refresh();
    } else {
        Skip(0);
    }
}

void StoriesApp::Stop() {
    teller_.Stop();
    Application::GetInstance().StopMusic();
}

void StoriesApp::ToggleFavorite() {
    if (teller_.Current() < 0)
        return;
    if (!favorites_.Toggle(StoryHash(teller_.Current())))
        ESP_LOGW(TAG, "Favorites are full");
    else
        Settings(kSettingsNamespace, true).SetString(kFavoritesKey, favorites_.Save());
    shown_story_ = -1;
    Refresh();
}

void StoriesApp::NextTimer() {
    size_t choice = 0;
    while (choice < std::size(kTimerMinutes) && kTimerMinutes[choice] != teller_.minutes())
        ++choice;
    teller_.SetMinutes(kTimerMinutes[(choice + 1) % std::size(kTimerMinutes)], NowMs());
    Refresh();
}

void StoriesApp::ChangeVolume(int delta) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    const int volume = (std::clamp(codec->output_volume() + delta, 0, 100) + 2) / 5 * 5;
    if (volume != codec->output_volume())
        codec->SetOutputVolume(volume);  // Saved, so it is kept after a restart
    volume_until_ms_ = NowMs() + 2000;
    Refresh();
}

std::string StoriesApp::StatusText(int64_t now_ms) const {
    using Phase = stories::Teller::Phase;
    using Error = stories::Teller::Error;
    if (now_ms < volume_until_ms_) {
        return Tr("Âm lượng ", "Volume ") +
               std::to_string(Board::GetInstance().GetAudioCodec()->output_volume()) + "%";
    }
    switch (teller_.phase()) {
        case Phase::kWaiting:
            return Application::GetInstance().IsNetworkReady()
                       ? Tr("Đang mở truyện...", "Opening the story...")
                       : Tr("Đang kết nối WiFi...", "Connecting to WiFi...");
        case Phase::kOpening:
            return Tr("Đang mở truyện...", "Opening the story...");
        case Phase::kPlaying:
            return Tr("Đang kể", "Playing");
        case Phase::kIdle:
            break;
    }
    if (teller_.error() == Error::kNoNetwork)
        return Tr("Chưa kết nối được WiFi", "No WiFi connection");
    if (teller_.error() == Error::kFailed)
        return Tr("Không mở được truyện này", "This story does not open");
    return Tr("Đã dừng", "Stopped");
}

void StoriesApp::Refresh() {
    const int64_t now_ms = NowMs();
    const int current = teller_.Current();
    const bool active = teller_.Active();

    std::string title;
    if (page_ != Page::kPlayer && active)
        title = story::At(current).title;
    else if (page_ == Page::kShelves)
        title = Tr("Kể chuyện", "Stories");
    else
        title = open_name_;
    SetText(title_label_, shown_title_, title);
    const bool link = page_ != Page::kPlayer && active;
    if (link != lv_obj_has_state(title_button_, LV_STATE_CHECKED)) {
        if (link)
            lv_obj_add_state(title_button_, LV_STATE_CHECKED);
        else
            lv_obj_remove_state(title_button_, LV_STATE_CHECKED);
    }

    if (page_ == Page::kList) {
        const int marked = active ? current : -2;
        if (marked != shown_story_) {
            shown_story_ = marked;
            for (size_t i = 0; i < open_stories_.size(); ++i) {
                lv_obj_t* row = lv_obj_get_child(list_page_, static_cast<int32_t>(i));
                if (open_stories_[i] == marked)
                    lv_obj_add_state(row, LV_STATE_CHECKED);
                else
                    lv_obj_remove_state(row, LV_STATE_CHECKED);
            }
        }
    }
    if (page_ != Page::kPlayer || current < 0)
        return;

    if (current != shown_story_) {
        shown_story_ = current;
        lv_label_set_text(story_label_, story::At(current).title);
        lv_obj_set_style_text_color(
            favorite_icon_,
            lv_color_hex(favorites_.Contains(StoryHash(current)) ? kFavoriteColor : 0xFFFFFF), 0);
    }
    const char* icon = active ? MATERIAL_SYMBOLS_STOP : MATERIAL_SYMBOLS_PLAY_ARROW;
    if (std::string(icon) != lv_label_get_text(play_icon_))
        lv_label_set_text(play_icon_, icon);
    SetText(status_label_, shown_status_, StatusText(now_ms));

    char timer[48];
    const int64_t remaining = teller_.RemainingMs(now_ms);
    if (teller_.minutes() == 0)
        snprintf(timer, sizeof(timer), Tr("Kể một truyện", "One story"));
    else if (remaining > 0)
        snprintf(timer, sizeof(timer), Tr("Tắt sau %d phút", "Off in %d min"),
                 static_cast<int>((remaining + 59999) / 60000));
    else
        snprintf(timer, sizeof(timer), Tr("Kể trong %d phút", "Play for %d min"),
                 teller_.minutes());
    SetText(timer_label_, shown_timer_, timer);
}

}  // namespace apps
