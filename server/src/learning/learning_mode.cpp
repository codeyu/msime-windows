#include "learning/learning_mode.h"

#include "config/value_config_items.h"
#include "engine/contracts/assets/assets.h"
#include "learning/japanese_glossary.h"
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
    static const JapaneseGlossary glossary = [] {
        JapaneseGlossary loaded;
        loaded.Load(string_to_wstring(CommonUtils::get_ime_data_path() + "\\" + metasequoia::assets::japanese_model));
        return loaded;
    }();
    for (EnglishIme::TranslationResult &result : results)
    {
        if (result.direction == EnglishIme::TranslationDirection::ChineseToEnglish && result.gloss.empty())
            result.gloss = glossary.Find(result.key);
    }
}
} // namespace learning
