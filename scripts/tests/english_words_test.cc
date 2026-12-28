// Host test for main/apps/english_words.cc; built and run by test_english_words.py.
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>
#include <string>

#include "english_words.h"

using namespace english;

static int failures = 0;
#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAILED line %d: %s\n", __LINE__, #cond);       \
            ++failures;                                            \
        }                                                          \
    } while (0)

static std::mt19937 engine(7);
static uint32_t TestRandom() { return static_cast<uint32_t>(engine()); }

static void TestTopics() {
    CHECK(TopicCount() >= 6 && TopicCount() <= 60);  // The menu scrolls
    std::map<std::string, std::string> clips;  // Clip name -> the text it speaks
    for (int t = 0; t < TopicCount(); ++t) {
        const Topic& topic = GetTopic(t);
        CHECK(topic.name != nullptr && topic.english != nullptr && topic.icon != nullptr);
        CHECK(topic.count >= Quiz::kChoices && topic.count <= Quiz::kMaxWords);
        std::set<std::string> english, vietnamese;
        for (int w = 0; w < topic.count; ++w) {
            const Word& word = topic.words[w];
            CHECK(word.en != nullptr && word.en[0] != '\0');
            CHECK(word.vi != nullptr && word.vi[0] != '\0');
            // A word fits an answer button in the large font; a phrase (with a
            // space or punctuation) gets the smaller font, on up to two lines.
            const bool phrase = strpbrk(word.en, " ,.!?'") != nullptr;
            CHECK(strlen(word.en) <= (phrase ? 18u : 11u));
            CHECK(strspn(word.en, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ ,.!?'") ==
                  strlen(word.en));
            // Two texts must not share a clip ("en_" + name + ".ogg" fits 31).
            std::string clip;
            for (const char* c = word.en; *c; ++c) {
                if (*c == ' ') clip += '_';
                else if (isalpha(static_cast<unsigned char>(*c)))
                    clip += static_cast<char>(tolower(static_cast<unsigned char>(*c)));
            }
            CHECK(clip.size() + 7 <= 31);
            auto [it, added] = clips.emplace(clip, word.en);
            CHECK(added || it->second == word.en);
            // Quiz buttons must be told apart, and so must the prompts.
            CHECK(english.insert(word.en).second);
            CHECK(vietnamese.insert(word.vi).second);
            if (topic.picture == Picture::kIcon) CHECK(word.icon != nullptr);
            if (strlen(word.en) + 8 > 31) CHECK(false);  // "img_" + word + ".bin" fits an asset name
        }
        // The number on the picture fits: up to three digits.
        if (topic.picture == Picture::kNumber) {
            CHECK(topic.first >= 0 && topic.step >= 1);
            CHECK(topic.first + (topic.count - 1) * topic.step <= 999);
        }
    }
}

static void TestQuizRound(int word_count) {
    Quiz quiz;
    quiz.Start(word_count, TestRandom);
    CHECK(quiz.Question() == 0 && quiz.Score() == 0 && !quiz.IsOver());

    std::set<int> asked;
    int previous = -1;
    int answer_positions[Quiz::kChoices] = {};
    int questions = 0;
    do {
        CHECK(!quiz.Answered());
        CHECK(quiz.Asked() != previous);  // Never the same word twice in a row
        previous = quiz.Asked();
        // Every word once before any repeats.
        if (questions < word_count) CHECK(asked.insert(quiz.Asked()).second);

        std::set<int> shown;
        int answer = -1;
        for (int i = 0; i < Quiz::kChoices; ++i) {
            CHECK(quiz.Choice(i) >= 0 && quiz.Choice(i) < word_count);
            CHECK(shown.insert(quiz.Choice(i)).second);  // Distinct buttons
            if (quiz.Choice(i) == quiz.Asked()) answer = i;
        }
        CHECK(answer >= 0);
        if (answer < 0) return;
        ++answer_positions[answer];

        // Odd questions: a wrong pick first, which costs the point.
        const bool miss = questions % 2 == 1;
        if (miss) {
            const int wrong = (answer + 1) % Quiz::kChoices;
            CHECK(quiz.Answer(wrong) == Quiz::Result::kWrong);
            CHECK(quiz.Tried(wrong));
            CHECK(quiz.Answer(wrong) == Quiz::Result::kIgnored);  // Already tried
            CHECK(!quiz.Next());  // Not answered yet
        }
        const int score = quiz.Score();
        CHECK(quiz.Answer(answer) == Quiz::Result::kRight);
        CHECK(quiz.Answered());
        CHECK(quiz.Score() == score + (miss ? 0 : 1));
        // Answered: the buttons hold still for the UI, and taps are ignored.
        CHECK(quiz.Choice(answer) == quiz.Asked());
        CHECK(quiz.Answer((answer + 2) % Quiz::kChoices) == Quiz::Result::kIgnored);
        ++questions;
    } while (quiz.Next());

    CHECK(questions == Quiz::kQuestions);
    CHECK(quiz.IsOver());
    CHECK(quiz.Score() == (Quiz::kQuestions + 1) / 2);
    CHECK(quiz.Answer(0) == Quiz::Result::kIgnored);
    CHECK(!quiz.Next());
    (void)answer_positions;
}

static void TestAnswerPositions() {
    // Over many questions the answer shows up on every button.
    Quiz quiz;
    int positions[Quiz::kChoices] = {};
    for (int round = 0; round < 20; ++round) {
        quiz.Start(10, TestRandom);
        do {
            for (int i = 0; i < Quiz::kChoices; ++i) {
                if (quiz.Choice(i) == quiz.Asked()) {
                    ++positions[i];
                    quiz.Answer(i);
                }
            }
        } while (quiz.Next());
    }
    for (int count : positions) CHECK(count > 20);
}

static void TestRestart() {
    Quiz quiz;
    quiz.Start(5, TestRandom);
    for (int i = 0; i < Quiz::kChoices; ++i) {
        if (quiz.Choice(i) == quiz.Asked()) quiz.Answer(i);
    }
    quiz.Next();
    quiz.Start(5, TestRandom);
    CHECK(quiz.Question() == 0 && quiz.Score() == 0 && !quiz.Answered());
}

static void TestGroups() {
    // Words 0-3 look alike (group 0), 4-5 too (group 1), 6 and 7 stand alone.
    const uint8_t groups[] = {0, 0, 0, 0, 1, 1, 2, 3};
    CHECK(Quiz::CountGroups(groups, 8) == 4);
    Quiz quiz;
    for (int round = 0; round < 20; ++round) {
        quiz.Start(8, TestRandom, groups);
        do {
            std::set<int> seen;
            for (int i = 0; i < Quiz::kChoices; ++i) {
                CHECK(seen.insert(groups[quiz.Choice(i)]).second);  // No look-alikes
                if (quiz.Choice(i) == quiz.Asked())
                    quiz.Answer(i);
            }
        } while (quiz.Next());
    }
    // Too few groups to tell apart: the groups are ignored rather than hang.
    const uint8_t two[] = {0, 0, 1, 1};
    CHECK(Quiz::CountGroups(two, 4) == 2);
    quiz.Start(4, TestRandom, two);
    CHECK(!quiz.IsOver());
}

static void TestSpelling() {
    CHECK(Spelling::Fits("cat") && Spelling::Fits("Monday"));
    CHECK(!Spelling::Fits("ox") && !Spelling::Fits("ice cream") && !Spelling::Fits("I'm"));
    CHECK(!Spelling::Fits("caterpillars"));  // Longer than the large font fits
    int topics_with_spelling = 0;
    for (int t = 0; t < TopicCount(); ++t) {
        const Topic& topic = GetTopic(t);
        if (Spelling::CountFitting(topic.words, topic.count) < 3)
            continue;
        ++topics_with_spelling;
        for (bool keep_first : {false, true}) {
            Spelling spelling;
            spelling.Start(topic.words, topic.count, keep_first, TestRandom);
            int questions = 0, previous = -1;
            do {
                const char* en = topic.words[spelling.Asked()].en;
                CHECK(Spelling::Fits(en));
                CHECK(spelling.Asked() != previous);
                previous = spelling.Asked();
                CHECK(spelling.Missing() >= (keep_first ? 1 : 0));
                CHECK(spelling.Missing() < static_cast<int>(strlen(en)));
                const char letter = en[spelling.Missing()];
                int right = -1;
                std::set<char> shown;
                for (int i = 0; i < Spelling::kChoices; ++i) {
                    const char c = spelling.Choice(i);
                    CHECK(shown.insert(static_cast<char>(tolower(c))).second);
                    // In the word's case, so the answer does not stand out.
                    CHECK(!!isupper(static_cast<unsigned char>(c)) ==
                          !!isupper(static_cast<unsigned char>(letter)));
                    if (c == letter)
                        right = i;
                }
                CHECK(right >= 0);
                if (right < 0)
                    return;
                if (questions % 2 == 1) {
                    const int wrong = (right + 1) % Spelling::kChoices;
                    CHECK(spelling.Answer(wrong) == Spelling::Result::kWrong);
                    CHECK(!spelling.Next());
                }
                CHECK(spelling.Answer(right) == Spelling::Result::kRight);
                CHECK(spelling.Answered());
                ++questions;
            } while (spelling.Next());
            CHECK(questions == Spelling::kQuestions);
            CHECK(spelling.Score() == (Spelling::kQuestions + 1) / 2);
        }
    }
    CHECK(topics_with_spelling >= TopicCount() / 2);
}

static void TestHard() {
    // Hard words are among the ten questions, up to kMaxHard of them.
    uint8_t hard[Quiz::kMaxWords] = {};
    for (int i : {3, 17, 20, 31}) hard[i] = 1;
    Quiz quiz;
    for (int round = 0; round < 50; ++round) {
        quiz.Start(Quiz::kMaxWords, TestRandom, nullptr, hard);
        std::set<int> asked;
        do {
            CHECK(asked.insert(quiz.Asked()).second);
            for (int i = 0; i < Quiz::kChoices; ++i) quiz.Answer(i);
        } while (quiz.Next());
        for (int i : {3, 17, 20, 31}) CHECK(asked.count(i) == 1);
    }
    // All hard, or a topic smaller than a round: no hang, no word twice in a row.
    for (int i = 0; i < Quiz::kMaxWords; ++i) hard[i] = 1;
    for (int count : {3, 7, 12, Quiz::kMaxWords}) {
        quiz.Start(count, TestRandom, nullptr, hard);
        int previous = -1;
        do {
            CHECK(quiz.Asked() != previous);
            previous = quiz.Asked();
            for (int i = 0; i < Quiz::kChoices; ++i) quiz.Answer(i);
        } while (quiz.Next());
    }

    const Word words[] = {{"I'm", ""}, {"cat", ""}, {"dog", ""}, {"cow", ""}, {"pig", ""},
                          {"hen", ""}, {"ant", ""}, {"bee", ""}, {"fox", ""}, {"rat", ""},
                          {"owl", ""}, {"bat", ""}, {"elk", ""}, {"emu", ""}, {"ape", ""}};
    uint8_t one[15] = {};
    one[14] = 1;
    Spelling spelling;
    for (int round = 0; round < 50; ++round) {
        spelling.Start(words, 15, false, TestRandom, one);
        bool found = false;
        do {
            found = found || spelling.Asked() == 14;
            const bool right = spelling.Answer(0) == Spelling::Result::kRight;
            CHECK(spelling.FirstTry() == right);
            spelling.Answer(1);
            spelling.Answer(2);
            CHECK(spelling.FirstTry() == right);
        } while (spelling.Next());
        CHECK(found);
    }
}

int main() {
    TestHard();
    TestTopics();
    TestGroups();
    TestSpelling();
    for (int count : {3, 4, 10, 11, 15, Quiz::kMaxWords}) TestQuizRound(count);
    TestAnswerPositions();
    TestRestart();
    if (failures == 0) printf("OK\n");
    return failures == 0 ? 0 : 1;
}
