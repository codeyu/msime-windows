#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <unordered_map>

namespace learning
{
// 简体中文词 -> 「日语写法; 假名」。数据取自已安装的日语词典 dict_japanese.dat，只收纯汉字词，
// 每个词只留最常用的一种写法和读音。建好之后不再占用词典文件。
class JapaneseGlossary
{
  public:
    // 文件缺失或损坏时返回 false，对照表保持为空。
    bool Load(const std::wstring &model_path);
    // 查不到时返回空串。
    std::string Find(std::string_view simplified) const;
    std::size_t Size() const
    {
        return entries_.size();
    }

  private:
    struct Entry
    {
        int cost = 0;
        std::string gloss;
    };

    bool Read(const char *data, std::size_t size);

    std::unordered_map<std::string, Entry> entries_;
};
} // namespace learning
