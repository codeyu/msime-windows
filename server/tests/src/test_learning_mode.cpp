#include "learning/japanese_glossary.h"
#include "learning/learning_mode.h"
#include "tests/includes/test_framework.h"
#include "tests/includes/test_utf8_path.h"
#include "typing/page_builder.h"

#include <windows.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace
{
namespace fs = std::filesystem;
using EnglishIme::TranslationDirection;
using learning::Mode;

struct Token
{
    std::string surface;
    std::string reading;
    int pos;
    int cost;
};

constexpr int kNoun = 1851;
constexpr int kGivenName = 1922;
constexpr int kPlace = 1924;
constexpr int kSuffix = 1949;

class ModelFile
{
  public:
    ModelFile() : path_(test::TempRoot() / (L"msime-learning-" + std::to_wstring(GetCurrentProcessId()) + L".dat"))
    {
    }
    ~ModelFile()
    {
        std::error_code ignored;
        fs::remove(path_, ignored);
    }
    ModelFile(const ModelFile &) = delete;
    ModelFile &operator=(const ModelFile &) = delete;

    std::wstring Write(const std::vector<Token> &tokens, std::uint64_t missing_string_bytes = 0) const
    {
        std::string strings;
        std::string records;
        const auto integer = [](std::string &out, std::uint64_t value, int width) {
            for (int i = 0; i < width; ++i)
                out.push_back(static_cast<char>((value >> (i * 8)) & 255));
        };
        for (const Token &token : tokens)
        {
            integer(records, strings.size(), 4);
            integer(records, token.reading.size(), 2);
            strings += token.reading;
            integer(records, strings.size(), 4);
            integer(records, token.surface.size(), 2);
            strings += token.surface;
            integer(records, token.pos, 2);
            integer(records, token.pos, 2);
            integer(records, static_cast<std::uint32_t>(token.cost), 4);
        }
        std::string file("MSJPDT1\0", 8);
        integer(file, 1, 4);
        integer(file, tokens.size(), 4);
        integer(file, 0, 4);
        integer(file, 0, 4);
        integer(file, 56, 8);
        integer(file, 56 + records.size(), 8);
        integer(file, 56 + records.size(), 8);
        integer(file, strings.size() - missing_string_bytes, 8);
        std::ofstream(path_, std::ios::binary | std::ios::trunc) << file << records << strings;
        return path_.wstring();
    }

  private:
    fs::path path_;
};
} // namespace

TEST_CASE(learning_mode_cycles_through_off_japanese_and_english)
{
    REQUIRE(learning::NextMode(Mode::Off) == Mode::Japanese);
    REQUIRE(learning::NextMode(Mode::Japanese) == Mode::English);
    REQUIRE(learning::NextMode(Mode::English) == Mode::Off);
    for (const Mode mode : {Mode::Off, Mode::Japanese, Mode::English})
        REQUIRE(learning::ModeFromConfig(learning::ConfigValue(mode)) == mode);
}

TEST_CASE(learning_mode_takes_over_only_the_directions_it_teaches)
{
    REQUIRE(learning::TargetLanguage(Mode::Off, TranslationDirection::ChineseToEnglish).empty());
    REQUIRE(learning::TargetLanguage(Mode::Off, TranslationDirection::EnglishToChinese).empty());
    REQUIRE(learning::TargetLanguage(Mode::Japanese, TranslationDirection::ChineseToEnglish) == "learn-ja");
    REQUIRE(learning::TargetLanguage(Mode::Japanese, TranslationDirection::EnglishToChinese).empty());
    REQUIRE(learning::TargetLanguage(Mode::English, TranslationDirection::ChineseToEnglish) == "en");
    REQUIRE(learning::TargetLanguage(Mode::English, TranslationDirection::EnglishToChinese) == "zh");
}

TEST_CASE(learning_mode_shows_the_kana_even_when_translations_are_cut_to_one_sense)
{
    typing::PageSettings settings;
    settings.chinese_gloss.single_sense = true;
    learning::AdjustPageSettings(Mode::Off, settings);
    REQUIRE(settings.chinese_gloss.single_sense);
    REQUIRE(!settings.chinese_phonetics);
    learning::AdjustPageSettings(Mode::Japanese, settings);
    REQUIRE(!settings.chinese_gloss.single_sense);
    REQUIRE(!settings.chinese_phonetics);
    learning::AdjustPageSettings(Mode::English, settings);
    REQUIRE(settings.chinese_phonetics);
}

TEST_CASE(japanese_glossary_finds_new_forms_by_their_simplified_spelling)
{
    const ModelFile file;
    learning::JapaneseGlossary glossary;
    REQUIRE(glossary.Load(file.Write({{"亀戸", "かめいど", kPlace, 4700},
                                      {"健康保険", "けんこうほけん", kNoun, 4600},
                                      {"弁当", "べんとう", kNoun, 4500},
                                      {"時々", "ときどき", kNoun, 2900}})));
    REQUIRE_EQ(glossary.Find("龟户"), std::string("亀戸; かめいど"));
    REQUIRE_EQ(glossary.Find("健康保险"), std::string("健康保険; けんこうほけん"));
    REQUIRE_EQ(glossary.Find("便当"), std::string("弁当; べんとう"));
    REQUIRE_EQ(glossary.Find("时时"), std::string("時々; ときどき"));
    REQUIRE(glossary.Find("不存在的词").empty());
}

TEST_CASE(japanese_glossary_keeps_the_common_reading_and_drops_misleading_ones)
{
    const ModelFile file;
    learning::JapaneseGlossary glossary;
    REQUIRE(glossary.Load(file.Write({{"時間", "ときま", kNoun, 5200},
                                      {"時間", "じかん", kNoun, 1},
                                      {"会社", "がいしゃ", kSuffix, 2000},
                                      {"会社", "かいしゃ", kNoun, 3150},
                                      {"公司", "こうじ", kGivenName, 100},
                                      {"朋友", "ほうゆう", kNoun, 6604},
                                      {"馬上", "まけ", kPlace, 5272},
                                      {"山", "さん", kSuffix, 1456},
                                      {"山", "やま", kNoun, 3791},
                                      {"食べ", "たべ", kNoun, 1},
                                      {"上", "かみ", kNoun, 1}})));
    REQUIRE_EQ(glossary.Find("时间"), std::string("時間; じかん"));
    REQUIRE_EQ(glossary.Find("会社"), std::string("会社; かいしゃ"));
    REQUIRE_EQ(glossary.Find("山"), std::string("山; やま"));
    REQUIRE_EQ(glossary.Find("上"), std::string("上; うえ"));
    REQUIRE(glossary.Find("公司").empty());
    REQUIRE(glossary.Find("朋友").empty());
    REQUIRE(glossary.Find("马上").empty());
    REQUIRE(glossary.Find("食べ").empty());
}

TEST_CASE(japanese_glossary_rejects_a_missing_or_damaged_dictionary)
{
    const ModelFile file;
    learning::JapaneseGlossary glossary;
    REQUIRE(!glossary.Load(L"Z:\\msime-no-such-directory\\dict_japanese.dat"));
    REQUIRE(!glossary.Load(file.Write({{"時間", "じかん", kNoun, 1}}, 4)));
    REQUIRE_EQ(glossary.Size(), std::size_t{0});
}
