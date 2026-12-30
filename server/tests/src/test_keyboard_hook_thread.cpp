#include "tests/includes/test_framework.h"

#include "window/keyboard_hook_thread.h"

#include <windows.h>

#include <atomic>

// 不装真钩子：测试期间不该经手用户的按键。系统把按键交给钩子线程，用的是和跨线程 SendMessage 一样的投递方式，
// 所以在装钩子的地方建一个窗口，能及时应答消息就说明按键不会被耽误。
namespace
{
std::atomic<int> g_removes{0};
DWORD g_install_thread = 0;
std::atomic<DWORD> g_remove_thread{0};
HWND g_probe = nullptr;

HHOOK InstallProbe(HOOKPROC)
{
    g_install_thread = GetCurrentThreadId();
    g_probe = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    return reinterpret_cast<HHOOK>(1);
}

BOOL WINAPI RemoveProbe(HHOOK)
{
    ++g_removes;
    g_remove_thread = GetCurrentThreadId();
    DestroyWindow(g_probe);
    return TRUE;
}

LRESULT CALLBACK PassThrough(int code, WPARAM wparam, LPARAM lparam)
{
    return CallNextHookEx(nullptr, code, wparam, lparam);
}

bool ProbeAnswers()
{
    DWORD_PTR ignored = 0;
    return SendMessageTimeoutW(g_probe, WM_NULL, 0, 0, SMTO_BLOCK, 5000, &ignored) != 0;
}
} // namespace

TEST_CASE(keyboard_hook_keeps_answering_while_the_caller_is_busy)
{
    KeyboardHookThread hook(PassThrough, InstallProbe, RemoveProbe);
    REQUIRE(hook.Start());
    REQUIRE(g_install_thread != GetCurrentThreadId());
    // 这条线程从头到尾不泵消息，等于界面一直在忙。
    REQUIRE(ProbeAnswers());
    REQUIRE(ProbeAnswers());
}

TEST_CASE(keyboard_hook_is_removed_on_its_own_thread_before_stop_returns)
{
    g_removes = 0;
    KeyboardHookThread hook(PassThrough, InstallProbe, RemoveProbe);
    for (int round = 1; round <= 50; ++round)
    {
        REQUIRE(hook.Start());
        REQUIRE(hook.Start());
        hook.Stop();
        REQUIRE_EQ(g_removes.load(), round);
        REQUIRE_EQ(g_remove_thread.load(), g_install_thread);
        REQUIRE(!IsWindow(g_probe));
    }
    hook.Stop();
    REQUIRE_EQ(g_removes.load(), 50);
}

TEST_CASE(keyboard_hook_is_removed_when_its_owner_goes_away)
{
    g_removes = 0;
    {
        KeyboardHookThread hook(PassThrough, InstallProbe, RemoveProbe);
        REQUIRE(hook.Start());
    }
    REQUIRE_EQ(g_removes.load(), 1);
}

TEST_CASE(keyboard_hook_that_cannot_be_installed_reports_failure_and_can_be_retried)
{
    static bool refuse = true;
    refuse = true;
    g_removes = 0;
    KeyboardHookThread hook(
        PassThrough, [](HOOKPROC proc) -> HHOOK { return refuse ? nullptr : InstallProbe(proc); }, RemoveProbe);
    REQUIRE(!hook.Start());
    hook.Stop();
    REQUIRE_EQ(g_removes.load(), 0);
    refuse = false;
    REQUIRE(hook.Start());
    REQUIRE(ProbeAnswers());
    hook.Stop();
    REQUIRE_EQ(g_removes.load(), 1);
}
