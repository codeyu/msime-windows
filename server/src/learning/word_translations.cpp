#include "learning/word_translations.h"

#include "utils/safe_file.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <system_error>
#include <utility>

namespace learning
{
namespace
{
constexpr std::uintmax_t kMaxFileSize = 32 * 1024 * 1024;
constexpr std::string_view kUtf8Bom = "\xEF\xBB\xBF";

bool IsUtf8(const std::string &text)
{
    return text.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
                                               static_cast<int>(text.size()), nullptr, 0) > 0;
}
} // namespace

bool WordTranslations::Load(const std::wstring &path)
{
    entries_.clear();
    text_.clear();
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error || size > kMaxFileSize)
        return false;
    std::optional<std::string> content = SafeFile::ReadWholeFile(path);
    if (!content || content->size() > kMaxFileSize || !IsUtf8(*content))
        return false;
    text_ = std::move(*content);

    std::string_view rest = text_;
    if (rest.substr(0, kUtf8Bom.size()) == kUtf8Bom)
        rest.remove_prefix(kUtf8Bom.size());
    while (!rest.empty())
    {
        const std::size_t end = (std::min)(rest.find('\n'), rest.size());
        std::string_view line = rest.substr(0, end);
        rest.remove_prefix((std::min)(end + 1, rest.size()));
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        if (line.empty() || line.front() == '#')
            continue;
        const std::size_t tab = (std::min)(line.find('\t'), line.size());
        const std::string_view gloss = line.substr((std::min)(tab + 1, line.size()));
        if (tab != 0)
            entries_.push_back({line.substr(0, tab), gloss.substr(0, gloss.find('\t'))});
    }
    std::stable_sort(entries_.begin(), entries_.end(),
                     [](const Entry &left, const Entry &right) { return left.word < right.word; });
    return true;
}

std::optional<std::string_view> WordTranslations::Find(std::string_view word) const
{
    const auto after = std::upper_bound(entries_.begin(), entries_.end(), word,
                                        [](std::string_view key, const Entry &entry) { return key < entry.word; });
    if (after == entries_.begin() || std::prev(after)->word != word)
        return std::nullopt;
    return std::prev(after)->gloss;
}
} // namespace learning
