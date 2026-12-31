#pragma once

#include "english/english_ime.h"

#include <string>
#include <string_view>
#include <vector>

namespace typing
{
struct PageSettings;
}

// 学习模式：打中文时，候选旁固定标出日语写法和假名，或英文释义和音标。只查本机词库，不联网。
// 主流程只在取翻译设置、发查询、收结果这几处问这里，关闭时所有函数都不改任何东西。
namespace learning
{
class JapaneseGlossary;
class WordTranslations;

enum class Mode
{
    Off,
    Japanese,
    English,
};

// 日语对照与在线日语译文用不同的目标语种标识，两边的缓存互不混用。
inline constexpr std::string_view kJapaneseTarget = "learn-ja";

constexpr Mode ModeFromConfig(std::string_view value)
{
    if (value == "ja")
        return Mode::Japanese;
    return value == "en" ? Mode::English : Mode::Off;
}

constexpr std::string_view ConfigValue(Mode mode)
{
    if (mode == Mode::Japanese)
        return "ja";
    return mode == Mode::English ? "en" : "off";
}

constexpr Mode NextMode(Mode mode)
{
    if (mode == Mode::Off)
        return Mode::Japanese;
    return mode == Mode::Japanese ? Mode::English : Mode::Off;
}

constexpr std::wstring_view BadgeText(Mode mode)
{
    if (mode == Mode::Japanese)
        return L"日语学习";
    return mode == Mode::English ? L"英语学习" : L"学习关闭";
}

// 这一方向的译文由学习模式接管时返回它的目标语种，否则返回空，按用户的翻译设置走。
constexpr std::string_view TargetLanguage(Mode mode, EnglishIme::TranslationDirection direction)
{
    const bool chinese_word = direction == EnglishIme::TranslationDirection::ChineseToEnglish;
    if (mode == Mode::Japanese)
        return chinese_word ? kJapaneseTarget : std::string_view{};
    if (mode == Mode::English)
        return chinese_word ? "en" : "zh";
    return {};
}

// 译词表里有这个词就以它为准（包括「不标注」），没有才用同形词对照。
std::string JapaneseGloss(const WordTranslations &translations, const JapaneseGlossary &glossary,
                          std::string_view word);

void AdjustPageSettings(Mode mode, typing::PageSettings &settings);

Mode CurrentMode();
bool IsActive();
// 切到下一个模式并写进配置，返回切换后的模式。写配置文件，不要在键盘钩子里调。
Mode SwitchToNextMode();
// 日语模式下给还没有释义的中文词补上日语对照。第一次调用时读词典建表，只在英文词库的后台线程上调。
void FillGlosses(std::vector<EnglishIme::TranslationResult> &results);
} // namespace learning
