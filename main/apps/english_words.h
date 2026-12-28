#pragma once

#include <cstdint>

// Words and quiz rules for the English learning app. Plain C++ with no LVGL or
// ESP-IDF, so the host tests can check them (scripts/tests/english_words_test.cc).
namespace english {

// How a topic's words are pictured on the card.
enum class Picture {
    kColor,   // A swatch in the word's color
    kNumber,  // The digit
    kIcon,    // The word's icon
    kLetter,  // The word's first letter ("C is for cat")
    // A picture from the assets (scripts/gen_english_images.py); the icon, or
    // else the first letter, when the assets do not have it.
    kImage,
};

struct Word {
    const char* en;
    const char* vi;
    uint32_t color = 0;          // Swatch color (kColor)
    const char* icon = nullptr;  // Material Symbols glyph (kIcon)
};

struct Topic {
    const char* name;  // Vietnamese; saved progress goes by it
    const char* english;
    const char* icon;  // Material Symbols glyph for the menu tile
    uint32_t color;    // Menu tile and card color
    Picture picture;
    const Word* words;
    int count;
    int first = 1;  // kNumber: the first word's number,
    int step = 1;   // and the step between words
};

int TopicCount();
const Topic& GetTopic(int index);

// A round of questions on one topic: show a word's picture and Vietnamese
// meaning, pick its English word from kChoices. Every word is asked once before
// any repeats. Only a right first try scores; a wrong pick may be retried.
class Quiz {
public:
    static constexpr int kChoices = 3;
    static constexpr int kQuestions = 10;
    static constexpr int kMaxWords = 32;
    using Random = uint32_t (*)();

    enum class Result { kIgnored, kWrong, kRight };

    // `word_count` is the topic's size, at least kChoices and at most kMaxWords.
    // With `groups` (one per word), the words on the buttons are from different
    // groups: for a game that shows pictures, words that look alike share a
    // group. There must be at least kChoices groups (CountGroups()).
    // With `hard` (one per word, nonzero for a word often missed), those words
    // come up first: up to kMaxHard of them among the round's questions.
    void Start(int word_count, Random random, const uint8_t* groups = nullptr,
               const uint8_t* hard = nullptr);
    static constexpr int kMaxHard = 6;  // The rest of a round is other words
    static int CountGroups(const uint8_t* groups, int word_count);
    // After kRight the question stays answered (so it can be shown) until Next().
    Result Answer(int choice);
    // Moves on to the next question. Returns false when the round is over.
    bool Next();

    int Question() const { return question_; }  // 0-based, kQuestions when done
    int Asked() const { return word_; }         // Index of the word asked
    bool Answered() const { return answered_; }
    int Choice(int i) const { return choices_[i]; }  // Word index on button i
    bool Tried(int i) const { return tried_[i]; }
    // The question was answered right at the first try.
    bool FirstTry() const { return answered_ && !missed_; }
    int Score() const { return score_; }
    bool IsOver() const { return question_ >= kQuestions; }

private:
    Random random_ = nullptr;
    int word_count_ = 0;
    uint8_t groups_[kMaxWords] = {};
    bool has_groups_ = false;
    uint8_t hard_[kMaxWords] = {};
    int order_[kMaxWords] = {};
    int next_in_order_ = 0;
    int question_ = 0;
    int word_ = 0;
    int choices_[kChoices] = {};
    bool tried_[kChoices] = {};
    bool missed_ = false;
    bool answered_ = false;
    int score_ = 0;

    void Ask();
    void Shuffle();
    bool SameGroup(int a, int b) const { return has_groups_ && groups_[a] == groups_[b]; }
};

// A round of spelling: show a word with one letter missing, pick the letter
// from kChoices. Only single words of plain letters are asked (Fits()).
class Spelling {
public:
    static constexpr int kChoices = 3;
    static constexpr int kQuestions = 10;
    static constexpr int kMinLength = 3;
    static constexpr int kMaxLength = 11;
    using Random = Quiz::Random;
    using Result = Quiz::Result;

    static bool Fits(const char* word);
    static int CountFitting(const Word* words, int count);

    // `words` must have at least one that fits. With `keep_first` the first
    // letter is never the missing one (the picture shows it). `hard` as in Quiz.
    void Start(const Word* words, int count, bool keep_first, Random random,
               const uint8_t* hard = nullptr);
    Result Answer(int choice);
    bool Next();

    int Question() const { return question_; }
    int Asked() const { return word_; }               // Index of the word asked
    int Missing() const { return missing_; }          // Position of the missing letter
    char Choice(int i) const { return choices_[i]; }  // In the word's case
    bool Tried(int i) const { return tried_[i]; }
    bool Answered() const { return answered_; }
    // The question was answered right at the first try.
    bool FirstTry() const { return answered_ && !missed_; }
    int Score() const { return score_; }
    bool IsOver() const { return question_ >= kQuestions; }

private:
    const Word* words_ = nullptr;
    Random random_ = nullptr;
    bool keep_first_ = false;
    int fitting_[Quiz::kMaxWords] = {};
    int fitting_count_ = 0;
    uint8_t hard_[Quiz::kMaxWords] = {};
    int order_[Quiz::kMaxWords] = {};
    int next_in_order_ = 0;
    int question_ = 0;
    int word_ = -1;
    int missing_ = 0;
    char choices_[kChoices] = {};
    int answer_ = 0;
    bool tried_[kChoices] = {};
    bool missed_ = false;
    bool answered_ = false;
    int score_ = 0;

    void Ask();
    void Shuffle();
};

}  // namespace english
