#include "english_app.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_random.h>

#include "application.h"
#include "assets.h"
#include "assets/lang_config.h"
#include "english_words.h"
#include "language.h"
#include "material_symbols.h"
#include "settings.h"
#include "ui_helpers.h"

LV_FONT_DECLARE(font_material_symbols_16_4);

#define TAG "EnglishApp"

namespace apps {

using english::Picture;
using english::Quiz;
using english::Topic;
using english::Word;

namespace {

constexpr uint32_t kRightColor = 0x2E7D32;
constexpr uint32_t kWrongColor = 0xC62828;
constexpr uint32_t kMutedText = 0xB0BEC5;
constexpr uint32_t kStarColor = 0xFFCA28;
constexpr int kPicture = 104;     // Card picture diameter
constexpr int kTallPicture = 184;  // On a tall screen
constexpr int kButtonRow = 56;    // Bottom buttons height
constexpr uint32_t kNextQuestionMs = 1500;  // Time to hear the word

constexpr const char* kSettingsNamespace = "english";

// Today as a day number, or 0 until the server has set the clock.
int Today() {
    const std::time_t seconds = std::time(nullptr);
    std::tm local = {};
    localtime_r(&seconds, &local);
    if (local.tm_year + 1900 < 2025)
        return 0;
    return english::Progress::DayNumber(local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
}

std::string StarText(int count) {
    std::string text;
    for (int i = 0; i < count; ++i)
        text += MATERIAL_SYMBOLS_STAR;
    return text;
}

uint32_t HardwareRandom() { return esp_random(); }

// The English words are ASCII, so a large built-in Latin font fits them; the
// theme font (Vietnamese) is used when that font is not enabled.
const lv_font_t* WordFont() {
#if LV_FONT_MONTSERRAT_28
    return &lv_font_montserrat_28;
#else
    return nullptr;
#endif
}

// Played from the main task: the sound queue may block, the touch UI must not.
void PlaySound(std::string_view sound) {
    auto& app = Application::GetInstance();
    app.Schedule([&app, sound]() { app.PlaySound(sound); });
}

// The word's clip in the assets partition: lower case, spaces as underscores,
// punctuation dropped ("I'm fine." is en_im_fine.ogg). Must match clip_name()
// in scripts/gen_english_audio.py.
std::string ClipName(const char* word) {
    std::string name = "en_";
    for (const char* c = word; *c != '\0'; ++c) {
        if (*c == ' ')
            name += '_';
        else if (*c >= 'A' && *c <= 'Z')
            name += static_cast<char>(*c - 'A' + 'a');
        else if (*c >= 'a' && *c <= 'z')
            name += *c;
    }
    return name + ".ogg";
}

// The word's picture in the assets partition. Must match image_name() in
// scripts/gen_english_images.py.
constexpr int kImageSize = 88;
// Longest answer shown in the large font; english_words_test checks the limit.
constexpr size_t kLargeWordChars = 11;
std::string ImageName(const char* word) {
    std::string name = "img_";
    for (const char* c = word; *c != '\0'; ++c) name += *c == ' ' ? '_' : *c;
    return name + ".bin";
}

// Pictures and clips the assets partition has no room for can be on the SD
// card, in <card>/english/ with the same names. They are read once into PSRAM
// and kept there, up to kSdCacheBytes; past that they are not shown.
constexpr size_t kSdCacheBytes = 2 * 1024 * 1024;
constexpr size_t kMaxClipBytes = 64 * 1024;

class SdFiles {
public:
    void SetDir(std::string dir) { dir_ = std::move(dir); }

    // The whole file, or nullptr when there is no card, no such file, the
    // file is the wrong size (`exact` > 0) or larger than `max`, or the cache
    // is full.
    const uint8_t* Get(const std::string& name, size_t exact, size_t max, size_t& size) {
        if (dir_.empty() || missing_.count(name) != 0)
            return nullptr;
        auto found = files_.find(name);
        if (found != files_.end()) {
            size = found->second.size;
            return found->second.data;
        }
        const uint8_t* data = Read(name, exact, max, size);
        if (data == nullptr)
            missing_.insert(name);  // Not looked for again
        return data;
    }

private:
    struct File {
        uint8_t* data;
        size_t size;
    };
    std::string dir_;
    std::map<std::string, File> files_;  // Never freed: LVGL images point here
    std::set<std::string> missing_;
    size_t cached_ = 0;

    const uint8_t* Read(const std::string& name, size_t exact, size_t max, size_t& size) {
        const std::string path = dir_ + "/" + name;
        FILE* file = fopen(path.c_str(), "rb");
        if (file == nullptr)
            return nullptr;
        fseek(file, 0, SEEK_END);
        const long length = ftell(file);
        fseek(file, 0, SEEK_SET);
        uint8_t* data = nullptr;
        const bool fits = length > 0 && static_cast<size_t>(length) <= max &&
                          (exact == 0 || static_cast<size_t>(length) == exact) &&
                          cached_ + length <= kSdCacheBytes;
        if (fits)
            data = static_cast<uint8_t*>(heap_caps_malloc(length, MALLOC_CAP_SPIRAM));
        if (data != nullptr && fread(data, 1, length, file) != static_cast<size_t>(length)) {
            heap_caps_free(data);
            data = nullptr;
        }
        fclose(file);
        if (data == nullptr) {
            ESP_LOGW(TAG, "Cannot use %s (%ld bytes)", path.c_str(), length);
            return nullptr;
        }
        cached_ += length;
        size = length;
        files_[name] = File{data, size};
        return data;
    }
};

SdFiles& Sd() {
    static SdFiles files;
    return files;
}

// Points `dsc` at the word's picture, in the memory-mapped assets or else read
// from the SD card. False when neither has it.
bool LoadPicture(const char* word, lv_image_dsc_t& dsc) {
    if (dsc.data != nullptr) return true;
    void* data = nullptr;
    size_t size = 0;
    constexpr size_t kBytes = kImageSize * kImageSize * 3;  // RGB565 + alpha
    const std::string name = ImageName(word);
    if (!Assets::GetInstance().GetAssetData(name, data, size) || size != kBytes) {
        data = const_cast<uint8_t*>(Sd().Get(name, kBytes, kBytes, size));
        if (data == nullptr)
            return false;
    }
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
    dsc.header.w = kImageSize;
    dsc.header.h = kImageSize;
    dsc.header.stride = kImageSize * 2;
    dsc.data_size = kBytes;
    dsc.data = static_cast<const uint8_t*>(data);
    return true;
}

// The word's clip, in the assets or on the SD card; empty when neither has it.
std::string_view FindClip(const char* word) {
    void* data = nullptr;
    size_t size = 0;
    const std::string name = ClipName(word);
    if (Assets::GetInstance().GetAssetData(name, data, size))
        return std::string_view(static_cast<const char*>(data), size);
    const uint8_t* sd = Sd().Get(name, 0, kMaxClipBytes, size);
    return sd != nullptr ? std::string_view(reinterpret_cast<const char*>(sd), size)
                         : std::string_view();
}

// Says the word, unless a conversation has the speaker or the clip is missing
// (assets from before the clips were added).
void SayWord(const char* word) {
    const std::string_view clip = FindClip(word);
    if (clip.empty()) {
        return;
    }
    auto& app = Application::GetInstance();
    if (app.GetDeviceState() != kDeviceStateIdle) return;
    // Memory-mapped flash, valid while the assets are applied, or kept in PSRAM.
    app.Schedule([&app, clip]() {
        if (app.GetDeviceState() == kDeviceStateIdle) app.PlaySound(clip);
    });
}

lv_obj_t* MakeText(lv_obj_t* parent, const char* text = "", uint32_t color = 0xFFFFFF) {
    lv_obj_t* label = lv_label_create(parent);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

const char* TopicName(const Topic& topic) { return Tr(topic.name, topic.english); }

void SetWordFont(lv_obj_t* label) {
    if (const lv_font_t* font = WordFont()) lv_obj_set_style_text_font(label, font, 0);
}

// Scales a label about its center, for glyphs larger than the fonts on board.
void Enlarge(lv_obj_t* label, int percent) {
    lv_obj_set_style_transform_pivot_x(label, lv_pct(50), 0);
    lv_obj_set_style_transform_pivot_y(label, lv_pct(50), 0);
    lv_obj_set_style_transform_scale(label, 256 * percent / 100, 0);
}

// On a tall screen the text goes under the picture instead of beside it.
bool Tall() { return LV_VER_RES > LV_HOR_RES; }

// A round picture of a word: a color swatch, a digit, an icon or a letter.
class WordPicture {
public:
    WordPicture(lv_obj_t* parent, const Topic& topic, int size = kPicture)
        : topic_(topic),
          zoom_(std::max(100, size * 100 / kPicture)),
          image_dscs_(topic.count, lv_image_dsc_t{}) {
        circle_ = lv_obj_create(parent);
        PlainBox(circle_);
        lv_obj_set_size(circle_, size, size);
        lv_obj_set_style_radius(circle_, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_border_color(circle_, lv_color_hex(0x546E7A), 0);

        glyph_ = MakeText(circle_);
        lv_obj_center(glyph_);
        image_ = lv_image_create(circle_);
        lv_obj_center(image_);
        if (zoom_ != 100)
            lv_image_set_scale(image_, 256 * zoom_ / 100);
        lv_obj_add_flag(image_, LV_OBJ_FLAG_HIDDEN);
        // The image passes taps on to the circle (which says the word).
        lv_obj_remove_flag(image_, LV_OBJ_FLAG_CLICKABLE);
    }

    lv_obj_t* obj() const { return circle_; }

    // How the word is pictured: the topic's way, or for a missing picture
    // (assets without the pictures) the icon, or else the letter.
    Picture Resolve(int index) {
        if (topic_.picture != Picture::kImage)
            return topic_.picture;
        if (LoadPicture(topic_.words[index].en, image_dscs_[index]))
            return Picture::kImage;
        return topic_.words[index].icon != nullptr ? Picture::kIcon : Picture::kLetter;
    }

    // What the picture shows, as text: words with the same look the same.
    std::string Look(int index) {
        const Picture picture = Resolve(index);
        char text[12] = "";
        Text(index, picture, text, sizeof(text));
        switch (picture) {
            case Picture::kColor:
                return "c" + std::to_string(topic_.words[index].color);
            case Picture::kImage:
                return std::string("p") + topic_.words[index].en;
            default:
                return std::string("t") + text;
        }
    }

    // Outlines the picture, to mark a pick right or wrong; Show() clears it.
    void Mark(uint32_t color) {
        lv_obj_set_style_border_color(circle_, lv_color_hex(color), 0);
        lv_obj_set_style_border_width(circle_, 5, 0);
    }

    void Show(int index) {
        const Word& word = topic_.words[index];
        char text[12] = "";
        uint32_t fill = topic_.color;
        const Picture picture = Resolve(index);
        const bool show_image = picture == Picture::kImage;
        if (show_image) {
            lv_image_set_src(image_, &image_dscs_[index]);
            fill = kImageBackground;  // Emoji colors read best on a light disc
        } else if (picture == Picture::kColor) {
            fill = word.color;
        }
        Text(index, picture, text, sizeof(text));
        SetGlyphStyle(picture);
        lv_obj_set_style_bg_color(circle_, lv_color_hex(fill), 0);
        // A dark swatch on the dark background needs an outline.
        lv_obj_set_style_border_color(circle_, lv_color_hex(0x546E7A), 0);
        lv_obj_set_style_border_width(circle_, picture == Picture::kColor ? 3 : 0, 0);
        lv_label_set_text(glyph_, text);
        if (show_image) {
            lv_obj_remove_flag(image_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(glyph_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(image_, LV_OBJ_FLAG_HIDDEN);
            lv_obj_remove_flag(glyph_, LV_OBJ_FLAG_HIDDEN);
        }
    }

private:
    static constexpr uint32_t kImageBackground = 0xECEFF1;
    const Topic& topic_;
    const int zoom_;  // Percent, for a circle larger than kPicture
    lv_obj_t* circle_ = nullptr;
    lv_obj_t* glyph_ = nullptr;
    lv_obj_t* image_ = nullptr;
    std::vector<lv_image_dsc_t> image_dscs_;
    Picture glyph_style_ = Picture::kColor;  // Plain text

    // One image descriptor per word: LVGL caches decoded images by descriptor
    // address, so a reused descriptor could show the previous picture.

    void Text(int index, Picture picture, char* text, size_t size) const {
        const Word& word = topic_.words[index];
        switch (picture) {
            case Picture::kNumber:
                snprintf(text, size, "%d", topic_.first + index * topic_.step);
                break;
            case Picture::kIcon:
                snprintf(text, size, "%s", word.icon);
                break;
            case Picture::kLetter:
                text[0] = word.en[0] >= 'a' && word.en[0] <= 'z'
                              ? static_cast<char>(word.en[0] - 'a' + 'A')
                              : word.en[0];
                text[1] = '\0';
                break;
            default:
                break;
        }
    }

    void SetGlyphStyle(Picture picture) {
        if (picture == Picture::kImage || picture == glyph_style_) return;
        glyph_style_ = picture;
        if (picture == Picture::kIcon) {
            lv_obj_set_style_text_font(glyph_, &font_material_symbols_30_4, 0);
            Enlarge(glyph_, 200 * zoom_ / 100);
        } else if (picture == Picture::kNumber || picture == Picture::kLetter) {
            if (const lv_font_t* font = WordFont()) {
                lv_obj_set_style_text_font(glyph_, font, 0);
            } else {
                lv_obj_remove_local_style_prop(glyph_, LV_STYLE_TEXT_FONT, 0);
            }
            Enlarge(glyph_, (WordFont() != nullptr ? 170 : 220) * zoom_ / 100);
        }
    }
};

}  // namespace

// One open topic: word cards, and games over the same words: the quiz (pick
// the English word), listening (hear the word, pick its picture) and spelling
// (pick the missing letter).
class EnglishView {
public:
    // `on_round` runs when a round ends, with its stars already in `progress`.
    EnglishView(lv_obj_t* parent, const Topic& topic, english::Progress& progress,
                std::function<void()> on_round, std::function<void()> on_back,
                std::function<void()> on_talk)
        : topic_(topic),
          progress_(progress),
          on_round_(std::move(on_round)),
          on_back_(std::move(on_back)),
          on_talk_(std::move(on_talk)) {
        root_ = lv_obj_create(parent);
        PlainBox(root_);
        lv_obj_set_size(root_, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_color(root_, lv_color_hex(kBackground), 0);

        lv_obj_t* bar = MakeTopBar(root_, MATERIAL_SYMBOLS_ARROW_BACK, [this]() { Back(); });
        lv_obj_t* text = MakeTopBarText(bar);
        title_ = MakeText(text, TopicName(topic_));
        info_ = MakeText(text);

        BuildCards();
        BuildQuiz();
        BuildListen();
        BuildSpell();
        BuildGames();  // After the games, to know which this topic can play
        BuildResult();
        ShowCards();
    }

    ~EnglishView() {
        if (timer_ != nullptr) lv_timer_delete(timer_);
        lv_obj_delete(root_);
    }

private:
    enum class Mode { kCards, kGames, kQuiz, kListen, kSpell };

    const Topic& topic_;
    english::Progress& progress_;
    std::function<void()> on_round_;
    std::function<void()> on_back_;
    std::function<void()> on_talk_;
    lv_obj_t* root_ = nullptr;
    lv_obj_t* title_ = nullptr;
    lv_obj_t* info_ = nullptr;
    lv_obj_t* result_ = nullptr;  // A round's score, over the game
    lv_obj_t* result_stars_ = nullptr;
    lv_obj_t* result_missing_ = nullptr;
    uint8_t hard_[Quiz::kMaxWords] = {};  // Words to ask more often
    lv_timer_t* timer_ = nullptr;
    void (EnglishView::*after_)() = nullptr;  // What the timer runs
    Mode mode_ = Mode::kCards;

    // Cards
    lv_obj_t* cards_ = nullptr;
    std::unique_ptr<WordPicture> card_picture_;
    lv_obj_t* card_word_ = nullptr;
    lv_obj_t* card_meaning_ = nullptr;
    int card_ = 0;

    // The list of games
    lv_obj_t* games_ = nullptr;

    // Quiz: the picture and meaning, pick the English word.
    lv_obj_t* quiz_ = nullptr;
    std::unique_ptr<WordPicture> quiz_picture_;
    lv_obj_t* quiz_meaning_ = nullptr;
    lv_obj_t* choices_[Quiz::kChoices] = {};
    lv_obj_t* choice_labels_[Quiz::kChoices] = {};
    Quiz quiz_state_;

    // Listening: hear the word, pick its picture.
    static constexpr int kListenPicture = 92;
    lv_obj_t* listen_ = nullptr;
    std::unique_ptr<WordPicture> listen_pictures_[Quiz::kChoices];
    uint8_t look_groups_[Quiz::kMaxWords] = {};  // Words that look alike
    bool can_listen_ = false;
    Quiz listen_state_;

    // Spelling: the picture, meaning and word, pick the missing letter.
    lv_obj_t* spell_ = nullptr;
    std::unique_ptr<WordPicture> spell_picture_;
    lv_obj_t* spell_meaning_ = nullptr;
    lv_obj_t* spell_word_ = nullptr;
    lv_obj_t* letters_[english::Spelling::kChoices] = {};
    lv_obj_t* letter_labels_[english::Spelling::kChoices] = {};
    bool can_spell_ = false;
    bool keep_first_ = false;  // A picture shows the first letter
    english::Spelling spell_state_;

    lv_obj_t* MakePanel() {
        lv_obj_t* panel = lv_obj_create(root_);
        PlainBox(panel);
        lv_obj_set_size(panel, lv_pct(100), LV_VER_RES - kTopBar);
        lv_obj_set_style_bg_opa(panel, LV_OPA_TRANSP, 0);
        lv_obj_align(panel, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
        return panel;
    }

    lv_obj_t* MakeButton(lv_obj_t* parent, int w, int h, uint32_t color, std::function<void()> fn) {
        lv_obj_t* button = lv_button_create(parent);
        lv_obj_set_size(button, w, h);
        lv_obj_set_style_radius(button, 14, 0);
        lv_obj_set_style_shadow_width(button, 0, 0);
        lv_obj_set_style_pad_all(button, 0, 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(color), 0);
        BindClick(button, std::move(fn));
        return button;
    }

    // Quiz and spelling: the picture on the left and the answers on the right,
    // or on a tall screen the picture and its meaning above the answers.
    static void PlaceQuestion(lv_obj_t* picture) {
        lv_obj_align(picture, Tall() ? LV_ALIGN_TOP_MID : LV_ALIGN_TOP_LEFT, Tall() ? 0 : 12, 12);
    }
    static int AnswersLeft() { return Tall() ? 10 : 12 + kPicture + 16; }
    static int AnswersTop() { return Tall() ? 12 + kPicture + 56 : 0; }

    lv_obj_t* MakeMeaning(lv_obj_t* parent, lv_obj_t* picture) {
        lv_obj_t* meaning = MakeText(parent, "", kMutedText);
        lv_obj_set_width(meaning, kPicture + 16);
        lv_obj_set_style_text_align(meaning, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(meaning, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_align_to(meaning, picture, LV_ALIGN_OUT_BOTTOM_MID, 0, 6);
        return meaning;
    }

    void BuildCards() {
        cards_ = MakePanel();
        const bool tall = Tall();
        const int size = tall ? kTallPicture : kPicture;
        card_picture_ = std::make_unique<WordPicture>(cards_, topic_, size);
        lv_obj_align(card_picture_->obj(), tall ? LV_ALIGN_TOP_MID : LV_ALIGN_TOP_LEFT,
                     tall ? 0 : 14, 10);
        // Tapping the picture says the word again.
        lv_obj_add_flag(card_picture_->obj(), LV_OBJ_FLAG_CLICKABLE);
        BindClick(card_picture_->obj(), [this]() { SayWord(topic_.words[card_].en); });

        const int text_left = tall ? 8 : 14 + kPicture + 14;
        const int text_width = LV_HOR_RES - text_left - 8;
        card_word_ = MakeText(cards_);
        SetWordFont(card_word_);
        lv_obj_set_width(card_word_, text_width);
        lv_label_set_long_mode(card_word_, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_align(card_word_, LV_ALIGN_TOP_LEFT, text_left, tall ? 10 + size + 14 : 22);

        card_meaning_ = MakeText(cards_, "", kMutedText);
        lv_obj_set_width(card_meaning_, text_width);
        lv_label_set_long_mode(card_meaning_, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_align_to(card_meaning_, card_word_, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 8);

        if (tall) {
            lv_obj_set_style_text_align(card_word_, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_align(card_meaning_, LV_TEXT_ALIGN_CENTER, 0);
        }

        // Previous, talk, games, next.
        lv_obj_t* row = lv_obj_create(cards_);
        PlainBox(row);
        lv_obj_set_size(row, lv_pct(100), kButtonRow);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_align(row, LV_ALIGN_BOTTOM_MID, 0, -6);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        MakeIconButton(row, MATERIAL_SYMBOLS_KEYBOARD_ARROW_LEFT, 64, kButtonRow,
                       [this]() { ShowCard(card_ - 1); });
        MakeIconButton(row, MATERIAL_SYMBOLS_MIC, 64, kButtonRow, [this]() { on_talk_(); });
        lv_obj_t* games = MakeButton(row, 84, kButtonRow, kAccent, [this]() { ShowGames(); });
        lv_obj_center(MakeIconLabel(games, MATERIAL_SYMBOLS_SPORTS_ESPORTS));
        MakeIconButton(row, MATERIAL_SYMBOLS_KEYBOARD_ARROW_RIGHT, 64, kButtonRow,
                       [this]() { ShowCard(card_ + 1); });
    }

    void BuildGames() {
        games_ = MakePanel();
        lv_obj_set_flex_flow(games_, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(games_, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        AddGame(MATERIAL_SYMBOLS_HELP, Tr("Đố vui: chọn từ", "Quiz: pick the word"), 0x6A1B9A,
                [this]() { StartQuiz(); });
        if (can_listen_) {
            AddGame(MATERIAL_SYMBOLS_HEADPHONES, Tr("Nghe và chọn hình", "Listen and pick"),
                    0x00838F, [this]() { StartListen(); });
        }
        if (can_spell_) {
            AddGame(MATERIAL_SYMBOLS_EDIT_SQUARE, Tr("Điền chữ còn thiếu", "Missing letters"),
                    0xEF6C00, [this]() { StartSpell(); });
        }
    }

    void AddGame(const char* icon, const char* name, uint32_t color, std::function<void()> fn) {
        lv_obj_t* button = MakeButton(games_, 280, 50, color, std::move(fn));
        lv_obj_align(MakeIconLabel(button, icon), LV_ALIGN_LEFT_MID, 14, 0);
        lv_obj_align(MakeText(button, name), LV_ALIGN_LEFT_MID, 56, 0);
    }

    void BuildQuiz() {
        quiz_ = MakePanel();
        quiz_picture_ = std::make_unique<WordPicture>(quiz_, topic_);
        PlaceQuestion(quiz_picture_->obj());
        quiz_meaning_ = MakeMeaning(quiz_, quiz_picture_->obj());

        // The answers stacked on the right: long words fit, and big targets.
        const int left = AnswersLeft(), top = AnswersTop();
        const int w = LV_HOR_RES - left - 10, gap = 6;
        const int h = (LV_VER_RES - kTopBar - 28 - top) / Quiz::kChoices;
        for (int i = 0; i < Quiz::kChoices; ++i) {
            choices_[i] = MakeButton(quiz_, w, h, kSurface, [this, i]() { QuizAnswer(i); });
            lv_obj_set_pos(choices_[i], left, top + 6 + i * (h + gap));
            choice_labels_[i] = MakeText(choices_[i]);
            lv_obj_set_width(choice_labels_[i], w - 8);
            lv_obj_set_style_text_align(choice_labels_[i], LV_TEXT_ALIGN_CENTER, 0);
            lv_label_set_long_mode(choice_labels_[i], LV_LABEL_LONG_MODE_WRAP);
            lv_obj_center(choice_labels_[i]);
        }
    }

    void BuildListen() {
        listen_ = MakePanel();
        const int gap = (LV_HOR_RES - Quiz::kChoices * kListenPicture) / (Quiz::kChoices + 1);
        for (int i = 0; i < Quiz::kChoices; ++i) {
            listen_pictures_[i] = std::make_unique<WordPicture>(listen_, topic_, kListenPicture);
            lv_obj_t* picture = listen_pictures_[i]->obj();
            lv_obj_set_pos(picture, gap + i * (kListenPicture + gap), 14);
            lv_obj_add_flag(picture, LV_OBJ_FLAG_CLICKABLE);
            BindClick(picture, [this, i]() { ListenAnswer(i); });
        }
        // Hear the word again.
        lv_obj_t* again =
            MakeIconButton(listen_, MATERIAL_SYMBOLS_VOLUME_UP, 140, kButtonRow,
                           [this]() { SayWord(topic_.words[listen_state_.Asked()].en); });
        lv_obj_align(again, LV_ALIGN_BOTTOM_MID, 0, -10);

        // The game needs the clips, and pictures that tell the words apart.
        if (FindClip(topic_.words[0].en).empty())
            return;
        std::vector<std::string> looks;
        const int count = std::min(topic_.count, Quiz::kMaxWords);
        for (int i = 0; i < count; ++i) {
            const std::string look = listen_pictures_[0]->Look(i);
            auto it = std::find(looks.begin(), looks.end(), look);
            look_groups_[i] = static_cast<uint8_t>(it - looks.begin());
            if (it == looks.end())
                looks.push_back(look);
        }
        can_listen_ = Quiz::CountGroups(look_groups_, count) >= Quiz::kChoices;
    }

    void BuildSpell() {
        spell_ = MakePanel();
        spell_picture_ = std::make_unique<WordPicture>(spell_, topic_);
        PlaceQuestion(spell_picture_->obj());
        spell_meaning_ = MakeMeaning(spell_, spell_picture_->obj());

        const int left = AnswersLeft(), top = AnswersTop();
        const int w = LV_HOR_RES - left - 10;
        spell_word_ = MakeText(spell_);
        SetWordFont(spell_word_);
        lv_obj_set_width(spell_word_, w);
        lv_obj_set_style_text_align(spell_word_, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(spell_word_, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_pos(spell_word_, left, top + 22);

        const int size = 56, gap = (w - english::Spelling::kChoices * size) / 2;
        for (int i = 0; i < english::Spelling::kChoices; ++i) {
            letters_[i] = MakeButton(spell_, size, 64, kSurface, [this, i]() { SpellAnswer(i); });
            lv_obj_set_pos(letters_[i], left + i * (size + gap), top + 104);
            letter_labels_[i] = MakeText(letters_[i]);
            SetWordFont(letter_labels_[i]);
            lv_obj_center(letter_labels_[i]);
        }

        can_spell_ = english::Spelling::CountFitting(topic_.words, topic_.count) >= 3;
        for (int i = 0; i < topic_.count && !keep_first_; ++i) {
            keep_first_ = spell_picture_->Resolve(i) == Picture::kLetter;
        }
    }

    // A round's result, over the game; tap to play again.
    void BuildResult() {
        result_ = MakeText(root_);
        lv_obj_set_width(result_, 280);
        lv_obj_set_style_text_align(result_, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_bg_color(result_, lv_color_hex(kRightColor), 0);
        lv_obj_set_style_bg_opa(result_, LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(result_, 12, 0);
        // The round's stars above the text: a row for the earned and the missing.
        lv_obj_set_style_pad_top(result_, 50, 0);
        lv_obj_t* row = lv_obj_create(result_);
        PlainBox(row);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_align(row, LV_ALIGN_TOP_MID, 0, -42);
        result_stars_ = MakeIconLabel(row, "", kStarColor);
        result_missing_ = MakeIconLabel(row, "", 0x1B5E20);
        lv_obj_set_style_radius(result_, 12, 0);
        lv_obj_add_flag(result_, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(result_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_align(result_, LV_ALIGN_CENTER, 0, kTopBar / 2);
        BindClick(result_, [this]() { Restart(); });
    }

    void Back() {
        switch (mode_) {
            case Mode::kCards:
                on_back_();
                return;
            case Mode::kGames:
                ShowCards();
                return;
            default:
                ShowGames();  // From a game back to the list
                return;
        }
    }

    void StopTimer() {
        if (timer_ != nullptr) {
            lv_timer_delete(timer_);
            timer_ = nullptr;
        }
    }

    // Runs `next` once, after the word just found has been heard.
    void After(void (EnglishView::*next)()) {
        StopTimer();
        after_ = next;
        timer_ = lv_timer_create(
            [](lv_timer_t* t) {
                auto* self = static_cast<EnglishView*>(lv_timer_get_user_data(t));
                self->timer_ = nullptr;  // One-shot: LVGL deletes it after this call
                (self->*(self->after_))();
            },
            kNextQuestionMs, this);
        lv_timer_set_repeat_count(timer_, 1);
    }

    void Show(Mode mode, const char* title) {
        StopTimer();
        mode_ = mode;
        lv_obj_add_flag(result_, LV_OBJ_FLAG_HIDDEN);
        const std::pair<Mode, lv_obj_t*> panels[] = {{Mode::kCards, cards_},
                                                     {Mode::kGames, games_},
                                                     {Mode::kQuiz, quiz_},
                                                     {Mode::kListen, listen_},
                                                     {Mode::kSpell, spell_}};
        for (const auto& [m, panel] : panels) {
            if (m == mode)
                lv_obj_remove_flag(panel, LV_OBJ_FLAG_HIDDEN);
            else
                lv_obj_add_flag(panel, LV_OBJ_FLAG_HIDDEN);
        }
        lv_label_set_text(title_, title);
        lv_label_set_text(info_, "");
    }

    void ShowCards() {
        Show(Mode::kCards, TopicName(topic_));
        ShowCard(card_);
    }

    void ShowGames() { Show(Mode::kGames, Tr("Trò chơi", "Games")); }

    void ShowCard(int index) {
        card_ = (index + topic_.count) % topic_.count;
        const Word& word = topic_.words[card_];
        card_picture_->Show(card_);
        lv_label_set_text(card_word_, word.en);
        lv_label_set_text(card_meaning_, word.vi);
        // A phrase can wrap onto more lines; keep the meaning below it.
        lv_obj_update_layout(card_word_);
        lv_obj_align_to(card_meaning_, card_word_, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 8);
        lv_label_set_text_fmt(info_, "%d/%d", card_ + 1, topic_.count);
        SayWord(word.en);
    }

    void Restart() {
        switch (mode_) {
            case Mode::kQuiz:
                StartQuiz();
                return;
            case Mode::kListen:
                StartListen();
                return;
            case Mode::kSpell:
                StartSpell();
                return;
            default:
                return;
        }
    }

    // Marks the words to ask more often in the next round.
    const uint8_t* HardWords() {
        for (int i = 0; i < std::min(topic_.count, Quiz::kMaxWords); ++i)
            hard_[i] = progress_.IsHard(topic_.words[i].en) ? 1 : 0;
        return hard_;
    }

    void ShowResult(int score, int questions) {
        const int stars = english::Progress::StarsFor(score, questions);
        progress_.AddStars(topic_.name, stars);
        on_round_();
        const char* praise = score == questions            ? Tr("Xuất sắc!", "Excellent!")
                             : score * 10 >= questions * 7 ? Tr("Giỏi lắm!", "Well done!")
                                                           : Tr("Cố lên nhé!", "Keep trying!");
        const int days = progress_.Streak(Today());
        std::string row;
        if (days >= 2)
            row = std::string(Tr("\nHọc ", "\n")) + std::to_string(days) +
                  Tr(" ngày liền!", " days in a row!");
        lv_label_set_text_fmt(result_,
                              Tr("%s %d/%d%s\nChạm để chơi lại", "%s %d/%d%s\nTap to play again"),
                              praise, score, questions, row.c_str());
        lv_label_set_text(result_stars_, StarText(stars).c_str());
        lv_label_set_text(result_missing_, StarText(english::Progress::kMaxStars - stars).c_str());
        lv_obj_remove_flag(result_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(result_);
        lv_label_set_text_fmt(info_, "%d/%d", score, questions);
        PlaySound(Lang::Sounds::OGG_SUCCESS);
    }

    // Quiz

    void StartQuiz() {
        Show(Mode::kQuiz, Tr("Đố vui", "Quiz"));
        quiz_state_.Start(topic_.count, HardwareRandom, nullptr, HardWords());
        ShowQuestion();
    }

    void ShowQuestion() {
        const int asked = quiz_state_.Asked();
        quiz_picture_->Show(asked);
        lv_label_set_text(quiz_meaning_, topic_.words[asked].vi);
        for (int i = 0; i < Quiz::kChoices; ++i) {
            lv_obj_set_style_bg_color(choices_[i], lv_color_hex(kSurface), 0);
            const char* en = topic_.words[quiz_state_.Choice(i)].en;
            // A word in the large font; a phrase in the smaller theme font,
            // over two lines if need be.
            if (strlen(en) <= kLargeWordChars)
                SetWordFont(choice_labels_[i]);
            else
                lv_obj_remove_local_style_prop(choice_labels_[i], LV_STYLE_TEXT_FONT, 0);
            lv_label_set_text(choice_labels_[i], en);
        }
        lv_label_set_text_fmt(info_, "%d/%d", quiz_state_.Question() + 1, Quiz::kQuestions);
    }

    void QuizAnswer(int choice) {
        switch (quiz_state_.Answer(choice)) {
            case Quiz::Result::kIgnored:
                return;
            case Quiz::Result::kWrong:
                lv_obj_set_style_bg_color(choices_[choice], lv_color_hex(kWrongColor), 0);
                PlaySound(Lang::Sounds::OGG_VIBRATION);
                return;
            case Quiz::Result::kRight:
                lv_obj_set_style_bg_color(choices_[choice], lv_color_hex(kRightColor), 0);
                progress_.Answered(topic_.words[quiz_state_.Asked()].en, quiz_state_.FirstTry());
                // Hear the word just found (instead of the success chime).
                SayWord(topic_.words[quiz_state_.Asked()].en);
                After(&EnglishView::NextQuestion);
                return;
        }
    }

    void NextQuestion() {
        if (quiz_state_.Next())
            ShowQuestion();
        else
            ShowResult(quiz_state_.Score(), Quiz::kQuestions);
    }

    // Listening

    void StartListen() {
        Show(Mode::kListen, Tr("Nghe và chọn", "Listen"));
        listen_state_.Start(topic_.count, HardwareRandom, look_groups_, HardWords());
        ShowListen();
    }

    void ShowListen() {
        for (int i = 0; i < Quiz::kChoices; ++i) {
            listen_pictures_[i]->Show(listen_state_.Choice(i));
        }
        lv_label_set_text_fmt(info_, "%d/%d", listen_state_.Question() + 1, Quiz::kQuestions);
        SayWord(topic_.words[listen_state_.Asked()].en);
    }

    void ListenAnswer(int choice) {
        switch (listen_state_.Answer(choice)) {
            case Quiz::Result::kIgnored:
                return;
            case Quiz::Result::kWrong:
                listen_pictures_[choice]->Mark(kWrongColor);
                PlaySound(Lang::Sounds::OGG_VIBRATION);
                return;
            case Quiz::Result::kRight:
                listen_pictures_[choice]->Mark(kRightColor);
                progress_.Answered(topic_.words[listen_state_.Asked()].en,
                                   listen_state_.FirstTry());
                SayWord(topic_.words[listen_state_.Asked()].en);
                After(&EnglishView::NextListen);
                return;
        }
    }

    void NextListen() {
        if (listen_state_.Next())
            ShowListen();
        else
            ShowResult(listen_state_.Score(), Quiz::kQuestions);
    }

    // Spelling

    void StartSpell() {
        Show(Mode::kSpell, Tr("Điền chữ", "Spelling"));
        spell_state_.Start(topic_.words, topic_.count, keep_first_, HardwareRandom, HardWords());
        ShowSpell();
    }

    void ShowSpellWord(bool filled) {
        std::string text = topic_.words[spell_state_.Asked()].en;
        if (!filled)
            text[spell_state_.Missing()] = '_';
        lv_label_set_text(spell_word_, text.c_str());
    }

    void ShowSpell() {
        const int asked = spell_state_.Asked();
        spell_picture_->Show(asked);
        lv_label_set_text(spell_meaning_, topic_.words[asked].vi);
        ShowSpellWord(false);
        for (int i = 0; i < english::Spelling::kChoices; ++i) {
            lv_obj_set_style_bg_color(letters_[i], lv_color_hex(kSurface), 0);
            const char letter[2] = {spell_state_.Choice(i), '\0'};
            lv_label_set_text(letter_labels_[i], letter);
        }
        lv_label_set_text_fmt(info_, "%d/%d", spell_state_.Question() + 1,
                              english::Spelling::kQuestions);
    }

    void SpellAnswer(int choice) {
        switch (spell_state_.Answer(choice)) {
            case Quiz::Result::kIgnored:
                return;
            case Quiz::Result::kWrong:
                lv_obj_set_style_bg_color(letters_[choice], lv_color_hex(kWrongColor), 0);
                PlaySound(Lang::Sounds::OGG_VIBRATION);
                return;
            case Quiz::Result::kRight:
                lv_obj_set_style_bg_color(letters_[choice], lv_color_hex(kRightColor), 0);
                ShowSpellWord(true);
                progress_.Answered(topic_.words[spell_state_.Asked()].en, spell_state_.FirstTry());
                SayWord(topic_.words[spell_state_.Asked()].en);
                After(&EnglishView::NextSpell);
                return;
        }
    }

    void NextSpell() {
        if (spell_state_.Next())
            ShowSpell();
        else
            ShowResult(spell_state_.Score(), english::Spelling::kQuestions);
    }
};

EnglishApp::EnglishApp(std::function<void()> on_exit, std::function<void()> on_talk,
                       const std::string& sd_dir)
    : on_exit_(std::move(on_exit)), on_talk_(std::move(on_talk)) {
    if (!sd_dir.empty())
        Sd().SetDir(sd_dir + "/english");
    screen_ = MakeScreen();
    {
        Settings settings(kSettingsNamespace);
        progress_.Load(settings.GetString("hard"), settings.GetString("stars"),
                       settings.GetInt("last_day"), settings.GetInt("streak"));
    }
    BuildMenu();
    RefreshMenu();
    // The clock is set when the chatbot connects, maybe long after a round.
    lv_timer_create(
        [](lv_timer_t* t) {
            auto* self = static_cast<EnglishApp*>(lv_timer_get_user_data(t));
            if (self->day_pending_ && Today() != 0) {
                self->MarkStudied();
                self->SaveProgress();
                self->RefreshMenu();
            }
        },
        10000, this);
}

void EnglishApp::MarkStudied() {
    const int today = Today();
    day_pending_ = today == 0;
    if (today != 0)
        progress_.StudiedOn(today);
}

void EnglishApp::SaveProgress() {
    // NVS skips values that have not changed.
    Settings settings(kSettingsNamespace, true);
    settings.SetString("hard", progress_.SaveHard());
    settings.SetString("stars", progress_.SaveStars());
    settings.SetInt("last_day", progress_.last_day());
    settings.SetInt("streak", progress_.streak());
}

void EnglishApp::RefreshMenu() {
    const int days = progress_.Streak(Today());
    if (days > 0)
        lv_label_set_text_fmt(streak_label_, Tr("%d ngày", "%d days"), days);
    else
        lv_label_set_text(streak_label_, "");
    for (int i = 0; i < english::TopicCount(); ++i) {
        const int stars = progress_.Stars(english::GetTopic(i).name);
        lv_label_set_text(stars_[i].earned, StarText(stars).c_str());
        lv_label_set_text(stars_[i].missing,
                          StarText(english::Progress::kMaxStars - stars).c_str());
    }
}

EnglishApp::~EnglishApp() = default;

void EnglishApp::BuildMenu() {
    menu_ = lv_obj_create(screen_);
    PlainBox(menu_);
    lv_obj_set_size(menu_, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_opa(menu_, LV_OPA_TRANSP, 0);

    lv_obj_t* bar = MakeTopBar(menu_, MATERIAL_SYMBOLS_HOME, [this]() { on_exit_(); });
    lv_obj_t* text = MakeTopBarText(bar);
    MakeText(text, Tr("Tiếng Anh", "English"));
    // Days in a row with a finished round.
    streak_label_ = MakeText(text, "", kStarColor);

    // Two columns of tiles on a 320 pixel wide screen, more on a wider one, in a
    // list that scrolls under the top bar.
    lv_obj_t* list = lv_obj_create(menu_);
    PlainBox(list);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_bottom(list, 8, 0);
    lv_obj_set_pos(list, 0, kTopBar);
    lv_obj_set_size(list, lv_pct(100), LV_VER_RES - kTopBar);

    // A topic with pictures shows its first word's picture on the tile.
    covers_.assign(english::TopicCount(), lv_image_dsc_t{});
    const int h = 78, gap = 8, top = 4, picture = 48;
    const int name_left = picture + 6;
    const int columns = std::max<int>(2, LV_HOR_RES / 156);
    const int w = (LV_HOR_RES - gap * (columns + 1)) / columns;
    for (int i = 0; i < english::TopicCount(); ++i) {
        const Topic& topic = english::GetTopic(i);
        lv_obj_t* tile = lv_button_create(list);
        lv_obj_set_size(tile, w, h);
        lv_obj_set_pos(tile, gap + (i % columns) * (w + gap), top + (i / columns) * (h + 4));
        lv_obj_set_style_radius(tile, 14, 0);
        lv_obj_set_style_shadow_width(tile, 0, 0);
        lv_obj_set_style_pad_all(tile, 0, 0);
        lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);
        // Let a swipe that starts on a tile scroll the list.
        lv_obj_add_flag(tile, LV_OBJ_FLAG_SCROLL_CHAIN);
        lv_obj_set_style_bg_color(tile, lv_color_hex(topic.color), 0);
        if (topic.picture == Picture::kImage && LoadPicture(topic.words[0].en, covers_[i])) {
            lv_obj_t* image = lv_image_create(tile);
            lv_image_set_src(image, &covers_[i]);
            lv_obj_set_size(image, picture, picture);
            lv_image_set_inner_align(image, LV_IMAGE_ALIGN_STRETCH);
            lv_obj_remove_flag(image, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_align(image, LV_ALIGN_TOP_LEFT, 3, 6);
        } else {
            lv_obj_align(MakeIconLabel(tile, topic.icon), LV_ALIGN_TOP_LEFT, 12, 15);
        }
        // The name has the tile's height to itself: a long one takes three lines.
        lv_obj_t* name = MakeText(tile, TopicName(topic));
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_text_line_space(name, -4, 0);
        lv_obj_set_width(name, w - name_left - 2);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, name_left, 0);
        // Its stars under the picture, the missing ones a darker shade of the tile.
        Stars stars;
        const auto make_stars = [tile](lv_color_t color) {
            lv_obj_t* label = lv_label_create(tile);
            lv_obj_set_style_text_font(label, &font_material_symbols_16_4, 0);
            lv_obj_set_style_text_color(label, color, 0);
            lv_label_set_text(label, "");
            return label;
        };
        stars.earned = make_stars(lv_color_hex(kStarColor));
        stars.missing = make_stars(lv_color_darken(lv_color_hex(topic.color), LV_OPA_40));
        lv_obj_align(stars.earned, LV_ALIGN_BOTTOM_LEFT, 3, -4);
        // Three 16 px glyphs in all, the missing ones ending the row.
        lv_obj_align(stars.missing, LV_ALIGN_BOTTOM_LEFT, 3, -4);
        lv_obj_set_width(stars.missing, 16 * english::Progress::kMaxStars);
        lv_obj_set_style_text_align(stars.missing, LV_TEXT_ALIGN_RIGHT, 0);
        stars_.push_back(stars);
        BindClick(tile, [this, i]() { OpenTopic(i); });
    }
}

void EnglishApp::OpenTopic(int topic) {
    lv_obj_add_flag(menu_, LV_OBJ_FLAG_HIDDEN);
    view_ = std::make_unique<EnglishView>(
        screen_, english::GetTopic(topic), progress_,
        [this]() {
            MarkStudied();
            SaveProgress();
        },
        [this]() {
            // Runs inside the back button's click event, and closing the topic
            // deletes that button, so finish the event first.
            lv_async_call([](void* self) { static_cast<EnglishApp*>(self)->CloseView(); }, this);
        },
        on_talk_);
}

void EnglishApp::CloseView() {
    if (view_ != nullptr) {
        view_.reset();
        SaveProgress();  // Words missed in a round left halfway
    }
    RefreshMenu();
    lv_obj_remove_flag(menu_, LV_OBJ_FLAG_HIDDEN);
}

void EnglishApp::OnHide() { CloseView(); }

}  // namespace apps
