#include "launcher.h"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <utility>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>

#include "application.h"
#include "assets/lang_config.h"
#include "board.h"
#include "calculator_app.h"
#include "clock_app.h"
#include "display/display.h"
#include "display/lvgl_display/lvgl_theme.h"
#include "draw_app.h"
#include "english_app.h"
#include "english_progress.h"
#include "games_app.h"
#include "language.h"
#include "material_symbols.h"
#include "music/local_player.h"
#include "piano_app.h"
#include "settings.h"
#include "settings_app.h"
#include "stories_app.h"
#include "ui_helpers.h"

#define TAG "Launcher"


using namespace apps;

namespace {

constexpr uint32_t kChatColor = 0x1565C0;
constexpr uint32_t kMusicColor = 0x6A1B9A;
constexpr uint32_t kGamesColor = 0x2E7D32;
constexpr uint32_t kEnglishColor = 0xEF6C00;
constexpr uint32_t kCalculatorColor = 0x00838F;
constexpr uint32_t kClockColor = 0x5D4037;
constexpr uint32_t kDrawColor = 0xC2185B;
constexpr uint32_t kPianoColor = 0x283593;
constexpr uint32_t kSettingsColor = 0x455A64;
constexpr uint32_t kStoriesColor = 0xAD1457;
constexpr int kControlBar = 56;
constexpr const char* kPlayTimeNamespace = "playtime";
// Play time counts only while the child is touching the screen.
constexpr uint32_t kPlayIdleMs = 60000;
constexpr int64_t kTimeUpShowMs = 6000;
constexpr int64_t kPlayNoteShowMs = 5000;

// Today as a day number, or 0 until the server has set the clock.
int Today() {
    const std::time_t seconds = std::time(nullptr);
    std::tm local = {};
    localtime_r(&seconds, &local);
    if (local.tm_year + 1900 < 2025)
        return 0;
    return english::Progress::DayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

}  // namespace

Launcher::Launcher(Display* display, LocalMusicPlayer* player, std::string music_dir,
                   AppChangedCallback on_app_changed)
    : display_(display),
      player_(player),
      music_dir_(std::move(music_dir)),
      on_app_changed_(std::move(on_app_changed)) {
    DisplayLockGuard lock(display_);
    chat_screen_ = lv_screen_active();
    BuildWelcomeScreen();
    BuildHomeScreen();
    BuildMusicScreen();
    games_ = std::make_unique<GamesApp>([this]() { Show(App::kHome); });
    english_ = std::make_unique<EnglishApp>([this]() { Show(App::kHome); },
                                            [this]() {
                                                // Practise speaking: open the chatbot, listening.
                                                Show(App::kChat);
                                                auto& app = Application::GetInstance();
                                                if (app.GetDeviceState() == kDeviceStateIdle) {
                                                    app.ToggleChatState();
                                                }
                                            },
                                            music_dir_);
    calculator_ = std::make_unique<CalculatorApp>([this]() { Show(App::kHome); });
    clock_ = std::make_unique<ClockApp>([this]() { Show(App::kHome); });
    draw_ = std::make_unique<DrawApp>([this]() { Show(App::kHome); });
    piano_ = std::make_unique<PianoApp>([this]() { Show(App::kHome); });
    LoadPlayTime();
    settings_ = std::make_unique<SettingsApp>([this]() { Show(App::kHome); }, &play_time_,
                                              [this]() {
                                                  SavePlayTime();
                                                  // A new limit, or more time.
                                                  if (play_time_.LeftSeconds() > 60)
                                                      play_warned_ = false;
                                              });
    stories_ = std::make_unique<StoriesApp>([this]() { Show(App::kHome); });
    BuildHomeButton();
    BuildPlayNotices();
    SyncTextFont();
    lv_timer_create([](lv_timer_t* t) { static_cast<Launcher*>(lv_timer_get_user_data(t))->Tick(); },
                    150, this);
    Show(App::kWelcome);
}

Launcher::~Launcher() = default;

void Launcher::BuildWelcomeScreen() {
    welcome_screen_ = MakeScreen();

    // A friendly robot face: a rounded head with two eyes that blink and a smile.
    lv_obj_t* head = lv_obj_create(welcome_screen_);
    PlainBox(head);
    lv_obj_set_size(head, 136, 100);
    lv_obj_set_style_radius(head, 30, 0);
    lv_obj_set_style_bg_color(head, lv_color_hex(kChatColor), 0);
    lv_obj_align(head, LV_ALIGN_TOP_MID, 0, 34);

    lv_obj_t* antenna = lv_obj_create(welcome_screen_);
    PlainBox(antenna);
    lv_obj_set_size(antenna, 16, 16);
    lv_obj_set_style_radius(antenna, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(antenna, lv_color_hex(0xFFB300), 0);
    lv_obj_align_to(antenna, head, LV_ALIGN_OUT_TOP_MID, 0, -4);

    for (int i = 0; i < 2; ++i) {
        lv_obj_t* eye = lv_obj_create(head);
        PlainBox(eye);
        lv_obj_set_size(eye, 26, 34);
        lv_obj_set_style_radius(eye, 13, 0);
        lv_obj_set_style_bg_color(eye, lv_color_white(), 0);
        lv_obj_align(eye, LV_ALIGN_CENTER, i == 0 ? -30 : 30, -10);
        welcome_eyes_[i] = eye;
    }

    lv_obj_t* mouth = lv_obj_create(head);
    PlainBox(mouth);
    lv_obj_set_size(mouth, 44, 10);
    lv_obj_set_style_radius(mouth, 5, 0);
    lv_obj_set_style_bg_color(mouth, lv_color_white(), 0);
    lv_obj_align(mouth, LV_ALIGN_BOTTOM_MID, 0, -14);

    lv_obj_t* hello = lv_label_create(welcome_screen_);
    lv_label_set_text(hello, Lang::Strings::HELLO_MY_FRIEND);
    lv_obj_align(hello, LV_ALIGN_TOP_MID, 0, 152);

    welcome_status_ = lv_label_create(welcome_screen_);
    lv_obj_set_style_text_color(welcome_status_, lv_color_hex(0x9AA5AE), 0);
    lv_label_set_text(welcome_status_, Lang::Strings::PLEASE_WAIT);
    lv_obj_align(welcome_status_, LV_ALIGN_TOP_MID, 0, 186);
}

namespace {

// Draws `label` `percent` larger into an alpha-only image, once: shown in a
// color it is a fast fill. Scaling a label as it is drawn costs every frame.
bool RenderLarger(lv_obj_t* label, int percent, lv_image_dsc_t& dsc) {
    lv_obj_update_layout(label);
    lv_draw_buf_t* src = lv_snapshot_take(label, LV_COLOR_FORMAT_ARGB8888);
    if (src == nullptr)
        return false;
    const int sw = src->header.w, sh = src->header.h;
    const int dw = sw * percent / 100, dh = sh * percent / 100;
    auto* out = static_cast<uint8_t*>(heap_caps_malloc(dw * dh, MALLOC_CAP_SPIRAM));
    if (out == nullptr || sw < 2 || sh < 2) {
        heap_caps_free(out);
        lv_draw_buf_destroy(src);
        return false;
    }
    // Bilinear on the alpha.
    auto alpha = [&](int x, int y) {
        return static_cast<int>(src->data[y * src->header.stride + x * 4 + 3]);
    };
    for (int y = 0; y < dh; ++y) {
        const int fy = std::clamp((2 * y + 1) * sh * 128 / dh - 128, 0, (sh - 1) * 256);
        const int y0 = std::min(fy / 256, sh - 2), ty = fy - y0 * 256;
        for (int x = 0; x < dw; ++x) {
            const int fx = std::clamp((2 * x + 1) * sw * 128 / dw - 128, 0, (sw - 1) * 256);
            const int x0 = std::min(fx / 256, sw - 2), tx = fx - x0 * 256;
            const int top = alpha(x0, y0) * (256 - tx) + alpha(x0 + 1, y0) * tx;
            const int bottom = alpha(x0, y0 + 1) * (256 - tx) + alpha(x0 + 1, y0 + 1) * tx;
            out[y * dw + x] = static_cast<uint8_t>((top * (256 - ty) + bottom * ty) >> 16);
        }
    }
    lv_draw_buf_destroy(src);
    dsc = lv_image_dsc_t{};
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_A8;
    dsc.header.w = dw;
    dsc.header.h = dh;
    dsc.header.stride = dw;
    dsc.data_size = dw * dh;
    dsc.data = out;
    return true;
}

// Puts the label's large image in its place, or else scales the label.
void ShowLarger(lv_obj_t* label, int percent, lv_image_dsc_t& dsc, int y) {
    if (RenderLarger(label, percent, dsc)) {
        lv_obj_t* image = lv_image_create(lv_obj_get_parent(label));
        lv_image_set_src(image, &dsc);
        lv_obj_set_style_image_recolor(image, lv_obj_get_style_text_color(label, LV_PART_MAIN), 0);
        lv_obj_set_style_image_recolor_opa(image, LV_OPA_COVER, 0);
        lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(image, LV_ALIGN_CENTER, 0, y);
        lv_obj_delete(label);
        return;
    }
    lv_obj_set_style_transform_scale(label, 256 * percent / 100, 0);
    lv_obj_set_style_transform_pivot_x(label, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(label, lv_pct(50), 0);
    lv_obj_align(label, LV_ALIGN_CENTER, 0, y);
}

}  // namespace

void Launcher::BuildHomeScreen() {
    home_screen_ = MakeScreen();

    struct Tile {
        const char* icon;
        const char* name;
        uint32_t color;
        App app;
    };
    const Tile tiles[] = {
        {MATERIAL_SYMBOLS_MIC, "Chatbot", kChatColor, App::kChat},
        {MATERIAL_SYMBOLS_MUSIC_NOTE, Tr("Âm nhạc", "Music"), kMusicColor, App::kMusic},
        {MATERIAL_SYMBOLS_HEADPHONES, Tr("Truyện", "Stories"), kStoriesColor, App::kStories},
        {MATERIAL_SYMBOLS_SPORTS_ESPORTS, Tr("Trò chơi", "Games"), kGamesColor, App::kGames},
        {MATERIAL_SYMBOLS_LANGUAGE, Tr("Tiếng Anh", "English"), kEnglishColor, App::kEnglish},
        {MATERIAL_SYMBOLS_CALCULATE, Tr("Máy tính", "Calculator"), kCalculatorColor,
         App::kCalculator},
        {MATERIAL_SYMBOLS_SCHEDULE, Tr("Đồng hồ", "Clock"), kClockColor, App::kClock},
        {MATERIAL_SYMBOLS_EDIT_SQUARE, Tr("Vẽ", "Draw"), kDrawColor, App::kDraw},
        {MATERIAL_SYMBOLS_MUSIC_NOTE, "Piano", kPianoColor, App::kPiano},
        {MATERIAL_SYMBOLS_SETTINGS, Tr("Cài đặt", "Settings"), kSettingsColor, App::kSettings},
    };
    // Three large tiles a row under the battery status; the screen scrolls
    // up and down for the rows below.
    constexpr int kTileCount = sizeof(tiles) / sizeof(tiles[0]);
    constexpr int kPerRow = 3;
    const int gap = 8, top = 36, tile_h = 88;
    const int tile_w =
        (lv_display_get_horizontal_resolution(nullptr) - 16 - (kPerRow - 1) * gap) / kPerRow;
    lv_obj_add_flag(home_screen_, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(home_screen_, LV_DIR_VER);
    lv_obj_set_style_pad_bottom(home_screen_, gap, 0);
    home_images_.assign(2 * kTileCount, lv_image_dsc_t{});  // Not resized: tiles point in
    for (int i = 0; i < kTileCount; ++i) {
        lv_obj_t* tile = lv_button_create(home_screen_);
        lv_obj_set_size(tile, tile_w, tile_h);
        lv_obj_set_pos(tile, 8 + (i % kPerRow) * (tile_w + gap),
                       top + (i / kPerRow) * (tile_h + gap));
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_set_style_radius(tile, 18, 0);
        lv_obj_set_style_bg_color(tile, lv_color_hex(tiles[i].color), 0);
        lv_obj_set_style_bg_color(tile, lv_color_hex(tiles[i].color), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(tile, LV_OPA_80, LV_STATE_PRESSED);
        lv_obj_set_style_shadow_width(tile, 0, 0);

        lv_obj_t* icon = lv_label_create(tile);
        lv_obj_set_style_text_font(icon, &font_material_symbols_30_4, 0);
        lv_obj_set_style_text_color(icon, lv_color_white(), 0);
        lv_label_set_text(icon, tiles[i].icon);
        // Drawn larger than the icon font (30 px): what a child finds an app by.
        ShowLarger(icon, 170, home_images_[2 * i], -tile_h / 6);

        lv_obj_t* name = lv_label_create(tile);
        lv_obj_set_style_text_color(name, lv_color_white(), 0);
        lv_label_set_text(name, tiles[i].name);
        if (InEnglish()) {
            // The theme font is too wide for "Calculator" in a tile.
            lv_obj_set_style_text_font(name, &lv_font_montserrat_14, 0);
            ShowLarger(name, 120, home_images_[2 * i + 1], tile_h / 4 + 6);
        } else {
            // Only the theme font has the Vietnamese letters, once the assets load.
            lv_obj_set_style_text_letter_space(name, -1, 0);  // "Tiếng Anh" just fits
            lv_obj_align(name, LV_ALIGN_CENTER, 0, tile_h / 4 + 6);
        }

        const App app = tiles[i].app;
        BindClick(tile, [this, app]() { Show(app); });
        if (IsPlayApp(app))
            play_tiles_.push_back(tile);
    }
}

void Launcher::SetSettingsHooks(apps::SettingsHooks hooks) {
    clock_->SetHooks(hooks);
    settings_->SetHooks(std::move(hooks));
}

void Launcher::SetCharging(bool charging) { settings_->SetCharging(charging); }

bool Launcher::IsTellingStories() const { return stories_->Telling(); }

bool Launcher::NightLightOn() const { return clock_->NightLightOn(); }

int Launcher::SecondsToNextAlarm() const { return clock_->SecondsToNextRing(); }

bool Launcher::KeepsScreenOn() const {
    return clock_->AlarmRinging() || (current_ == App::kClock && !clock_->NightLightOn());
}

void Launcher::BuildMusicScreen() {
    music_screen_ = MakeScreen();
    const int width = lv_display_get_horizontal_resolution(nullptr);
    const int height = lv_display_get_vertical_resolution(nullptr);

    // Top bar: home, now playing, volume.
    lv_obj_t* bar = MakeTopBar(music_screen_, MATERIAL_SYMBOLS_HOME, [this]() { MusicBack(); });
    music_button_icon_ = lv_obj_get_child(lv_obj_get_child(bar, 0), 0);

    title_label_ = lv_label_create(bar);
    lv_obj_set_width(title_label_, width - kTopBarTitleLeft - kRightReserve - 56);
    lv_label_set_long_mode(title_label_, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_label_set_text(title_label_, Tr("Âm nhạc", "Music"));
    lv_obj_align(title_label_, LV_ALIGN_LEFT_MID, kTopBarTitleLeft, 0);

    volume_label_ = lv_label_create(bar);
    lv_obj_align(volume_label_, LV_ALIGN_RIGHT_MID, -kRightReserve, 0);

    // Track list: a scrolling column of buttons (lv_list is not enabled).
    track_list_ = lv_obj_create(music_screen_);
    lv_obj_set_size(track_list_, width, height - kTopBar - kControlBar);
    lv_obj_align(track_list_, LV_ALIGN_TOP_MID, 0, kTopBar);
    lv_obj_set_style_bg_color(track_list_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_border_width(track_list_, 0, 0);
    lv_obj_set_style_radius(track_list_, 0, 0);
    lv_obj_set_style_pad_all(track_list_, 4, 0);
    lv_obj_set_style_pad_row(track_list_, 2, 0);
    lv_obj_set_flex_flow(track_list_, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(track_list_, LV_DIR_VER);

    empty_label_ = lv_label_create(music_screen_);
    lv_obj_set_style_text_align(empty_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(empty_label_, LV_ALIGN_CENTER, 0, (kTopBar - kControlBar) / 2);
    lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);

    // Controls: shuffle, previous, play/pause, next, volume down, volume up.
    lv_obj_t* controls = lv_obj_create(music_screen_);
    PlainBox(controls);
    lv_obj_set_size(controls, width, kControlBar);
    lv_obj_set_style_bg_color(controls, lv_color_hex(kSurface), 0);
    lv_obj_align(controls, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(controls, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);

    const int bw = 48, bh = 44;
    // Shuffle: the icon font has none, so LVGL's own symbol, scaled up. Lit
    // in the accent color while on; remembered across restarts.
    shuffle_button_ = MakeIconButton(controls, "", bw, bh, [this]() {
        if (player_ == nullptr)
            return;
        const bool on = !player_->shuffle();
        player_->SetShuffle(on);
        Settings("music", true).SetBool("shuffle", on);
    });
    lv_obj_t* shuffle_icon = lv_obj_get_child(shuffle_button_, 0);
    lv_obj_set_style_text_font(shuffle_icon, &lv_font_montserrat_14, 0);
    lv_label_set_text(shuffle_icon, LV_SYMBOL_SHUFFLE);
    lv_obj_set_style_transform_scale(shuffle_icon, 256 * 3 / 2, 0);
    lv_obj_set_style_transform_pivot_x(shuffle_icon, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(shuffle_icon, lv_pct(50), 0);
    lv_obj_set_style_bg_color(shuffle_button_, lv_color_hex(kAccent), LV_STATE_CHECKED);
    if (player_ != nullptr) {
        player_->SetShuffle(Settings("music").GetBool("shuffle", false));
    }
    MakeIconButton(controls, MATERIAL_SYMBOLS_SKIP_PREVIOUS, bw, bh, [this]() {
        if (player_) player_->Previous();
    });
    lv_obj_t* play = MakeIconButton(controls, MATERIAL_SYMBOLS_PLAY_ARROW, bw, bh, [this]() {
        if (player_) player_->TogglePause();
    });
    play_icon_ = lv_obj_get_child(play, 0);
    MakeIconButton(controls, MATERIAL_SYMBOLS_SKIP_NEXT, bw, bh, [this]() {
        if (player_) player_->Next();
    });
    MakeIconButton(controls, MATERIAL_SYMBOLS_VOLUME_DOWN, bw, bh, [this]() { ChangeVolume(-10); });
    MakeIconButton(controls, MATERIAL_SYMBOLS_VOLUME_UP, bw, bh, [this]() { ChangeVolume(10); });
}

void Launcher::BuildHomeButton() {
    // Over the chatbot's full-screen UI, so it lives on the top layer and is
    // only shown while the chatbot app is open.
    // A corner is hard to hit, so touches count all the way to the screen edge.
    constexpr int kSize = 64;
    constexpr int kMargin = 12;
    home_button_ = MakeIconButton(lv_layer_top(), MATERIAL_SYMBOLS_HOME, kSize, kSize,
                                  [this]() { LeaveChat(); });
    lv_obj_set_style_radius(home_button_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(home_button_, LV_OPA_70, 0);
    lv_obj_set_ext_click_area(home_button_, kMargin);
    lv_obj_align(home_button_, LV_ALIGN_BOTTOM_LEFT, kMargin, -kMargin);
}

void Launcher::Show(App app) {
    // Out of play time for today: the home screen says so instead.
    const bool time_up = IsPlayApp(app) && play_time_.TimeUp();
    if (time_up)
        app = App::kHome;
    if (IsPlayApp(current_) && app != current_)
        SavePlayTime();
    // The chatbot must not talk over the music or a game, and a wake word heard
    // mid-game would pull the player out of it. It also frees CPU for both.
    const auto owns_speaker = [](App a) {
        return a == App::kMusic || a == App::kGames || a == App::kPiano;
    };
    if (current_ == App::kMusic && app != App::kMusic && player_) {
        player_->Stop();
    }
    if (current_ == App::kGames && app != App::kGames) {
        games_->OnHide();
    }
    if (current_ == App::kPiano && app != App::kPiano) {
        piano_->OnHide();
    }
    // A running timer keeps going while the chatbot answers a wake word.
    if (current_ == App::kClock && app != App::kClock && app != App::kChat) {
        clock_->OnHide();
    }
    // A wake word mid-sum keeps the sum for coming back from the chatbot.
    if (current_ == App::kCalculator && app != App::kCalculator && app != App::kChat) {
        calculator_->OnHide();
    }
    // Practising with the chatbot keeps the topic open for coming back.
    if (current_ == App::kEnglish && app != App::kEnglish && app != App::kChat) {
        english_->OnHide();
    }
    if (current_ == App::kSettings && app != App::kSettings) {
        settings_->OnHide();
    }
    if (current_ == App::kStories && app != App::kStories) {
        stories_->OnHide();
        // The playback winds down a moment later: not a reason to open the chatbot.
        if (Application::GetInstance().GetDeviceState() == kDeviceStateNotifying)
            chat_was_needed_ = true;
    }
    if (owns_speaker(app) != owns_speaker(current_)) {
        Application::GetInstance().SetChatSuspended(owns_speaker(app));
    }
    if (app == App::kMusic && current_ != App::kMusic) {
        ShowFolders();
    }

    // Opening the chatbot connects it, when the network starts on demand.
    if (app == App::kChat) {
        Application::GetInstance().RequestNetwork(false);
    }

    current_ = app;
    lv_obj_t* screen = chat_screen_;
    if (app == App::kHome)
        screen = home_screen_;
    if (app == App::kWelcome) screen = welcome_screen_;
    if (app == App::kMusic) screen = music_screen_;
    if (app == App::kGames) screen = games_->screen();
    if (app == App::kEnglish) screen = english_->screen();
    if (app == App::kCalculator)
        screen = calculator_->screen();
    if (app == App::kClock)
        screen = clock_->screen();
    if (app == App::kDraw)
        screen = draw_->screen();
    if (app == App::kPiano)
        screen = piano_->screen();
    if (app == App::kSettings) {
        screen = settings_->screen();
        settings_->OnShow();
    }
    if (app == App::kStories) {
        screen = stories_->screen();
        stories_->OnShow();
    }
    lv_screen_load(screen);
    ShowTimeUp(time_up);
    if (app == App::kChat) {
        lv_obj_remove_flag(home_button_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(home_button_, LV_OBJ_FLAG_HIDDEN);
    }
    shown_revision_ = UINT32_MAX;
    RefreshPlayer();
    ESP_LOGI(TAG, "App: %s",
             app == App::kWelcome      ? "welcome"
             : app == App::kHome       ? "home"
             : app == App::kMusic      ? "music"
             : app == App::kGames      ? "games"
             : app == App::kEnglish    ? "english"
             : app == App::kCalculator ? "calculator"
             : app == App::kClock      ? "clock"
             : app == App::kDraw       ? "draw"
             : app == App::kPiano      ? "piano"
             : app == App::kSettings   ? "settings"
             : app == App::kStories    ? "stories"
                                       : "chat");
    if (on_app_changed_) on_app_changed_(app);
}

bool Launcher::IsPlayApp(App app) {
    return app == App::kGames || app == App::kDraw || app == App::kPiano;
}

void Launcher::LoadPlayTime() {
    Settings settings(kPlayTimeNamespace);
    play_time_.Load(settings.GetInt("limit", 0), settings.GetInt("used", 0),
                    settings.GetInt("day", 0));
    ESP_LOGI(TAG, "Play time: limit %d min, played %d s on day %d", play_time_.limit_minutes(),
             play_time_.used_seconds(), play_time_.day());
}

void Launcher::SavePlayTime() {
    Settings settings(kPlayTimeNamespace, true);
    settings.SetInt("limit", play_time_.limit_minutes());
    settings.SetInt("used", play_time_.used_seconds());
    settings.SetInt("day", play_time_.day());
}

void Launcher::BuildPlayNotices() {
    // Over whichever screen is loaded, so they live on the top layer.
    time_up_panel_ = lv_obj_create(lv_layer_top());
    PlainBox(time_up_panel_);
    lv_obj_set_size(time_up_panel_, 260, 132);
    lv_obj_set_style_radius(time_up_panel_, 18, 0);
    lv_obj_set_style_bg_color(time_up_panel_, lv_color_hex(kClockColor), 0);
    lv_obj_set_style_bg_opa(time_up_panel_, LV_OPA_COVER, 0);
    lv_obj_center(time_up_panel_);
    lv_obj_add_flag(time_up_panel_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t* icon = MakeIconLabel(time_up_panel_, MATERIAL_SYMBOLS_SCHEDULE);
    lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_t* text = lv_label_create(time_up_panel_);
    lv_obj_set_style_text_color(text, lv_color_white(), 0);
    lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(text, 240);
    lv_label_set_long_mode(text, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_text(text, Tr("Hết giờ chơi hôm nay rồi!\nMai chơi tiếp nhé.",
                               "No more play time today!\nCome back tomorrow."));
    lv_obj_align(text, LV_ALIGN_BOTTOM_MID, 0, -14);
    BindClick(time_up_panel_, [this]() { ShowTimeUp(false); });
    lv_obj_add_flag(time_up_panel_, LV_OBJ_FLAG_HIDDEN);

    play_note_ = lv_label_create(lv_layer_top());
    lv_obj_set_style_bg_color(play_note_, lv_color_hex(kAccent), 0);
    lv_obj_set_style_bg_opa(play_note_, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(play_note_, lv_color_white(), 0);
    lv_obj_set_style_radius(play_note_, 12, 0);
    lv_obj_set_style_pad_hor(play_note_, 16, 0);
    lv_obj_set_style_pad_ver(play_note_, 8, 0);
    lv_label_set_text(play_note_, Tr("Còn 1 phút chơi nữa thôi!", "1 minute of play left!"));
    lv_obj_align(play_note_, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_add_flag(play_note_, LV_OBJ_FLAG_HIDDEN);
}

void Launcher::ShowTimeUp(bool show) {
    if (show) {
        time_up_until_ms_ = esp_timer_get_time() / 1000 + kTimeUpShowMs;
        lv_obj_add_flag(play_note_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(time_up_panel_, LV_OBJ_FLAG_HIDDEN);
    } else {
        time_up_until_ms_ = 0;
        lv_obj_add_flag(time_up_panel_, LV_OBJ_FLAG_HIDDEN);
    }
}

void Launcher::TickPlayTime() {
    const int64_t now_ms = esp_timer_get_time() / 1000;
    const int64_t step_ms = play_tick_ms_ == 0 ? 0 : now_ms - play_tick_ms_;
    play_tick_ms_ = now_ms;

    if (play_time_.SetToday(Today())) {
        SavePlayTime();
        if (play_time_.LeftSeconds() > 60)
            play_warned_ = false;
    }
    if (IsPlayApp(current_) && lv_display_get_inactive_time(nullptr) < kPlayIdleMs) {
        if (play_time_.AddPlayed(step_ms))
            SavePlayTime();
        if (play_time_.TimeUp()) {
            ESP_LOGI(TAG, "Play time is up for today");
            Show(current_);  // Closes it and shows why
        } else if (play_time_.limited() && !play_warned_ && play_time_.LeftSeconds() <= 60) {
            play_warned_ = true;
            play_note_until_ms_ = now_ms + kPlayNoteShowMs;
            lv_obj_remove_flag(play_note_, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (play_note_until_ms_ != 0 && (now_ms >= play_note_until_ms_ || !IsPlayApp(current_))) {
        play_note_until_ms_ = 0;
        lv_obj_add_flag(play_note_, LV_OBJ_FLAG_HIDDEN);
    }
    if (time_up_until_ms_ != 0 && now_ms >= time_up_until_ms_)
        ShowTimeUp(false);

    const bool dim = play_time_.TimeUp();
    if (dim != tiles_dimmed_) {
        tiles_dimmed_ = dim;
        for (lv_obj_t* tile : play_tiles_)
            lv_obj_set_style_opa(tile, dim ? LV_OPA_40 : LV_OPA_COVER, 0);
    }
}

bool Launcher::HandleBootButton() {
    if (current_ == App::kGames || current_ == App::kPiano) {
        return true;  // Nothing to do: the chatbot is paused, and the app plays on
    }
    if (current_ != App::kMusic || player_ == nullptr) {
        return false;
    }
    player_->TogglePause();
    return true;
}

lv_obj_t* Launcher::AddMusicRow(const std::string& text, std::function<void()> on_click) {
    lv_obj_t* item = lv_button_create(track_list_);
    lv_obj_set_width(item, lv_pct(100));
    lv_obj_set_height(item, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_ver(item, 8, 0);
    lv_obj_set_style_pad_hor(item, 10, 0);
    lv_obj_set_style_radius(item, 8, 0);
    lv_obj_set_style_shadow_width(item, 0, 0);
    lv_obj_set_style_bg_color(item, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_color(item, lv_color_hex(kAccent), LV_STATE_CHECKED);
    lv_obj_set_style_text_color(item, lv_color_white(), 0);
    lv_obj_set_style_border_width(item, 0, 0);
    lv_obj_t* name = lv_label_create(item);
    lv_obj_set_width(name, lv_pct(100));
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(name, text.c_str());
    BindClick(item, std::move(on_click));
    return item;
}

std::string Launcher::FolderName(const std::string& folder) const {
    if (folder == music_dir_)
        return Tr("Thẻ SD", "SD card");
    if (folder.compare(0, music_dir_.size() + 1, music_dir_ + "/") == 0) {
        return folder.substr(music_dir_.size() + 1);
    }
    return folder;
}

void Launcher::ShowFolders() {
    folders_.clear();
    if (player_ != nullptr && !music_dir_.empty()) {
        for (const auto& folder : player_->ListFolders(music_dir_)) {
            folders_.push_back(folder.path);
        }
    }

    showing_folders_ = true;
    lv_label_set_text(music_button_icon_, MATERIAL_SYMBOLS_HOME);
    lv_obj_clean(track_list_);
    for (const auto& folder : folders_) {
        AddMusicRow(FolderName(folder), [this, folder]() { OpenFolder(folder); });
    }
    lv_obj_scroll_to_y(track_list_, 0, LV_ANIM_OFF);

    if (folders_.empty()) {
        lv_label_set_text(empty_label_,
                          music_dir_.empty()
                              ? Tr("Không có thẻ SD", "No SD card")
                              : Tr("Thẻ SD không có nhạc\n(MP3, M4A, AAC, FLAC, WAV)",
                                   "No music on the SD card\n(MP3, M4A, AAC, FLAC, WAV)"));
        lv_obj_remove_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    }
    shown_revision_ = UINT32_MAX;
    RefreshPlayer();
}

void Launcher::OpenFolder(const std::string& folder) {
    if (player_ == nullptr)
        return;
    // Coming back to the folder that is playing keeps it playing.
    if (folder != open_folder_ || player_->TrackCount() == 0) {
        player_->Scan(folder, false);  // Stops the music from another folder
        open_folder_ = folder;
    }
    showing_folders_ = false;
    lv_label_set_text(music_button_icon_, MATERIAL_SYMBOLS_ARROW_BACK);
    lv_obj_clean(track_list_);
    const size_t count = player_->TrackCount();
    for (size_t i = 0; i < count; ++i) {
        AddMusicRow(player_->TrackName(i), [this, i]() {
            if (player_)
                player_->Play(i);
        });
    }
    lv_obj_scroll_to_y(track_list_, 0, LV_ANIM_OFF);
    if (count == 0) {
        lv_label_set_text(empty_label_, Tr("Thư mục này không có nhạc", "No music in this folder"));
        lv_obj_remove_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(empty_label_, LV_OBJ_FLAG_HIDDEN);
    }
    shown_revision_ = UINT32_MAX;
    RefreshPlayer();
}

void Launcher::MusicBack() {
    if (!showing_folders_) {
        ShowFolders();  // The song keeps playing while another folder is picked
    } else {
        Show(App::kHome);
    }
}

void Launcher::ChangeVolume(int delta) {
    SetVolume(Board::GetInstance().GetAudioCodec()->output_volume() + delta, true);
}

void Launcher::SetVolume(int volume, bool round) {
    auto* codec = Board::GetInstance().GetAudioCodec();
    volume = std::clamp(volume, 0, 100);
    if (round) volume = (volume + 2) / 5 * 5;  // Whole steps of five
    if (volume == codec->output_volume()) return;
    codec->SetOutputVolume(volume);  // Saved, so it is kept after a restart
    shown_revision_ = UINT32_MAX;
    RefreshPlayer();
}

void Launcher::RefreshPlayer() {
    if (current_ != App::kMusic) return;

    char volume[8];
    snprintf(volume, sizeof(volume), "%d%%", Board::GetInstance().GetAudioCodec()->output_volume());
    lv_label_set_text(volume_label_, volume);

    if (player_ == nullptr) return;
    uint32_t revision = player_->Revision();
    if (revision == shown_revision_) return;
    shown_revision_ = revision;

    auto state = player_->GetState();
    int current = player_->CurrentIndex();
    lv_label_set_text(play_icon_, state == LocalMusicPlayer::State::kPlaying ? MATERIAL_SYMBOLS_PAUSE
                                                                             : MATERIAL_SYMBOLS_PLAY_ARROW);
    if (player_->shuffle()) {
        lv_obj_add_state(shuffle_button_, LV_STATE_CHECKED);
    } else {
        lv_obj_remove_state(shuffle_button_, LV_STATE_CHECKED);
    }
    const bool active = current >= 0 && state != LocalMusicPlayer::State::kStopped;
    std::string title = active             ? player_->TrackName(current)
                        : showing_folders_ ? std::string(Tr("Âm nhạc", "Music"))
                                           : FolderName(open_folder_);
    lv_label_set_text(title_label_, title.c_str());

    // Highlight the song playing, or in the folder list the folder it is from.
    uint32_t children = lv_obj_get_child_count(track_list_);
    for (uint32_t i = 0; i < children; ++i) {
        lv_obj_t* item = lv_obj_get_child(track_list_, i);
        const bool playing = showing_folders_
                                 ? active && i < folders_.size() && folders_[i] == open_folder_
                                 : active && static_cast<int>(i) == current;
        if (playing) {
            lv_obj_add_state(item, LV_STATE_CHECKED);
            lv_obj_scroll_to_view(item, LV_ANIM_ON);
        } else {
            lv_obj_remove_state(item, LV_STATE_CHECKED);
        }
    }
}

void Launcher::SyncTextFont() {
    // The theme font covers the build language (e.g. Vietnamese song names) and is
    // replaced when the assets load. Labels inherit it from their screen.
    auto* theme = static_cast<LvglTheme*>(display_->GetTheme());
    auto font = theme != nullptr ? theme->text_font() : nullptr;
    if (font == nullptr || font == text_font_) return;
    for (lv_obj_t* screen :
         {welcome_screen_, home_screen_, music_screen_, games_->screen(), english_->screen(),
          calculator_->screen(), clock_->screen(), draw_->screen(), piano_->screen(),
          settings_->screen(), stories_->screen()}) {
        lv_obj_set_style_text_font(screen, font->font(), 0);
    }
    // The top layer is no screen: its notes are set one by one.
    lv_obj_set_style_text_font(time_up_panel_, font->font(), 0);
    lv_obj_set_style_text_font(play_note_, font->font(), 0);
    clock_->SetTextFont(font->font());
    text_font_ = std::move(font);
}

bool Launcher::ChatNeeded() {
    auto state = Application::GetInstance().GetDeviceState();
    // Every boot passes through activating for a few seconds; staying there
    // means the device is waiting for its activation code to be entered,
    // which the chatbot screen shows.
    const int64_t now_ms = esp_timer_get_time() / 1000;
    if (state != kDeviceStateActivating) {
        activating_since_ms_ = 0;
    } else if (activating_since_ms_ == 0) {
        activating_since_ms_ = now_ms;
    }
    // A slow server must not close Stories, which waits for the activation too.
    const int64_t code_ms = current_ == App::kStories ? 20000 : 5000;
    bool waiting_for_code = activating_since_ms_ != 0 && now_ms - activating_since_ms_ > code_ms;
    // A conversation, server playback, WiFi setup or upgrade started, or a
    // conversation waits for the network to come up: show it.
    bool busy = (state != kDeviceStateIdle && state != kDeviceStateUnknown &&
                 state != kDeviceStateStarting && state != kDeviceStateActivating &&
                 !(state == kDeviceStateNotifying && current_ == App::kStories)) ||
                Application::GetInstance().IsChatPending();
    // Only when it starts: a user who left the chatbot mid-conversation (the
    // home button) is not pulled straight back while it winds down.
    const bool needed = busy || waiting_for_code;
    const bool started = needed && !chat_was_needed_;
    chat_was_needed_ = needed;
    return started;
}

void Launcher::LeaveChat() {
    // The home button ends the conversation: the user is leaving it.
    auto& app = Application::GetInstance();
    switch (app.GetDeviceState()) {
        case kDeviceStateListening:
            app.ToggleChatState();  // Closes the audio channel
            break;
        case kDeviceStateSpeaking:
            // Stop the reply (from the main task, which owns the protocol); it
            // then listens, and Tick() closes that.
            app.Schedule([&app]() { app.AbortSpeaking(kAbortReasonNone); });
            end_chat_pending_ = true;
            break;
        case kDeviceStateConnecting:
            end_chat_pending_ = true;  // Tick() closes it once it listens
            break;
        default:
            break;
    }
    Show(App::kHome);
}

void Launcher::TickWelcome(bool chat_started) {
    if (chat_started) {
        Show(App::kChat);
        return;
    }
    const int64_t now_ms = esp_timer_get_time() / 1000;
    if (Application::GetInstance().GetDeviceState() != kDeviceStateIdle) {
        idle_since_ms_ = 0;
    } else if (idle_since_ms_ == 0) {
        idle_since_ms_ = now_ms;
    } else if (now_ms - idle_since_ms_ >= kWelcomeIdleMs) {
        Show(App::kHome);
        return;
    }

    // Blink about every 3 s, and animate the dots after "please wait".
    ++welcome_ticks_;
    const int eye_height = welcome_ticks_ % 20 == 0 ? 6 : 34;
    for (lv_obj_t* eye : welcome_eyes_) {
        lv_obj_set_height(eye, eye_height);
    }
    if (welcome_ticks_ % 3 == 0) {
        std::string text = Lang::Strings::PLEASE_WAIT;
        while (!text.empty() && text.back() == '.') text.pop_back();
        text.append((welcome_ticks_ / 3) % 4, '.');
        lv_label_set_text(welcome_status_, text.c_str());
    }
}

void Launcher::Tick() {
    SyncTextFont();
    TickPlayTime();
    // Evaluated on every tick so that starts are seen as they happen.
    const bool chat_started = ChatNeeded();
    if (end_chat_pending_) {
        auto state = Application::GetInstance().GetDeviceState();
        if (state == kDeviceStateListening) {
            Application::GetInstance().ToggleChatState();
            end_chat_pending_ = false;
        } else if (state != kDeviceStateSpeaking && state != kDeviceStateConnecting) {
            end_chat_pending_ = false;
        }
    }
    if (current_ == App::kWelcome) {
        TickWelcome(chat_started);
    }
    if (current_ == App::kStories) {
        stories_->Tick();
    }
    if (current_ == App::kSettings) {
        // The chatbot can change the volume too ("nói to lên").
        settings_->Refresh();
    }
    if (current_ == App::kHome || current_ == App::kEnglish || current_ == App::kCalculator ||
        current_ == App::kClock || current_ == App::kDraw || current_ == App::kSettings ||
        current_ == App::kStories) {
        // A wake word or BOOT starts a conversation: show it.
        if (chat_started && !end_chat_pending_) {
            Show(App::kChat);
        }
    } else if (current_ == App::kMusic) {
        RefreshPlayer();
    }
}
