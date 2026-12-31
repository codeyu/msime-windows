#pragma once

#include <cstdint>
#include <optional>

// 复制方声明「不要记录」的几种约定。密码管理器和浏览器的密码页靠它们不让密码留进剪贴板历史；
// 前两种由 Windows 定义，系统自带的剪贴板历史（Win+V）同样遵守，第三种是更早的剪贴板工具之间的约定。
namespace ClipboardPrivacy
{
inline constexpr wchar_t kExcludeFromMonitors[] = L"ExcludeClipboardContentFromMonitorProcessing";
inline constexpr wchar_t kCanIncludeInHistory[] = L"CanIncludeInClipboardHistory";
inline constexpr wchar_t kViewerIgnore[] = L"Clipboard Viewer Ignore";

struct Marks
{
    // 这两种格式只要出现就算，不看内容。
    bool exclude_from_monitors = false;
    bool viewer_ignore = false;
    // 这种要看值：0 不许进历史，非 0 允许。出现了却读不出值时 history_value 为空。
    bool history_mark_present = false;
    std::optional<std::uint32_t> history_value;
};

// 声明了但读不出来的，按不许记录处理：多漏一条历史，好过存下一条密码。
constexpr bool MayRecord(const Marks &marks)
{
    if (marks.exclude_from_monitors || marks.viewer_ignore)
        return false;
    return !marks.history_mark_present || (marks.history_value.has_value() && *marks.history_value != 0);
}
} // namespace ClipboardPrivacy
