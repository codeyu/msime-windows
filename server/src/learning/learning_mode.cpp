#include "learning/learning_mode.h"

#include "config/value_config_items.h"
#include "engine/contracts/assets/assets.h"
#include "learning/japanese_glossary.h"
#include "learning/word_translations.h"
#include "typing/page_builder.h"
#include "utils/common_utils.h"

namespace learning
{
void AdjustPageSettings(Mode mode, typing::PageSettings &settings)
{
    if (mode == Mode::Off)
        return;
    // 写法和假名、几条英文释义都是要看的内容，不能只留第一条。
    settings.chinese_gloss.single_sense = false;
    if (mode == Mode::English)
    {
        settings.chinese_phonetics = true;
        settings.english_phonetics = true;
    }
}

std::string JapaneseGloss(const WordTranslations &translations, const JapaneseGlossary &glossary, std::string_view word)
{
    if (const std::optional<std::string_view> listed = translations.Find(word))
        return std::string(*listed);
    return glossary.Find(word);
}

Mode CurrentMode()
{
    return ModeFromConfig(GetConfiguredChoice(ChoiceConfig::LearningMode));
}

bool IsActive()
{
    return CurrentMode() != Mode::Off;
}

Mode SwitchToNextMode()
{
    SetConfiguredChoice(ChoiceConfig::LearningMode, std::string(ConfigValue(NextMode(CurrentMode()))));
    return CurrentMode();
}

void FillGlosses(std::vector<EnglishIme::TranslationResult> &results)
{
    if (CurrentMode() != Mode::Japanese)
        return;
    struct Data
    {
        WordTranslations translations;
        JapaneseGlossary glossary;
        Data()
        {
            const std::wstring directory = CommonUtils::get_ime_data_path_w() + L"\\";
            translations.Load(directory + kJapaneseWordListName);
            glossary.Load(directory + string_to_wstring(metasequoia::assets::japanese_model));
        }
    };
    static const Data data;
    for (EnglishIme::TranslationResult &result : results)
    {
        if (result.direction == EnglishIme::TranslationDirection::ChineseToEnglish && result.gloss.empty())
            result.gloss = JapaneseGloss(data.translations, data.glossary, result.key);
    }
}
} // namespace learning
