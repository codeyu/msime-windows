#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace learning
{
// 用户自己放在数据目录里的中日译词表。安装包不带这个文件，没有它时只用同形词对照。
inline constexpr wchar_t kJapaneseWordListName[] = L"learning_ja.tsv";

// 每行「中文<Tab>译词; 译词」，UTF-8。只有中文没有译词的行表示这个词不标注；`#` 开头的是注释。
class WordTranslations
{
  public:
    WordTranslations() = default;
    // 索引指着 text_ 里的内容，不能拷贝或移动。
    WordTranslations(const WordTranslations &) = delete;
    WordTranslations &operator=(const WordTranslations &) = delete;

    // 文件缺失、过大或不是 UTF-8 时返回 false，表保持为空。
    bool Load(const std::wstring &path);
    // 不在表里返回 nullopt；在表里但不标注返回空串。同一个词出现多次时以最后一行为准。
    std::optional<std::string_view> Find(std::string_view word) const;
    std::size_t Size() const
    {
        return entries_.size();
    }

  private:
    struct Entry
    {
        std::string_view word;
        std::string_view gloss;
    };

    std::string text_;
    std::vector<Entry> entries_;
};
} // namespace learning
