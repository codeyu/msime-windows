#pragma once

#include <windows.h>

#include <future>
#include <system_error>
#include <thread>

// 在自己的线程上装全局低级键盘钩子。系统把每一次按键都交给装钩子的那条线程，等它处理完才往下送，
// 所以这条线程只泵消息，不画界面也不做别的事。
class KeyboardHookThread
{
  public:
    using Install = HHOOK (*)(HOOKPROC);
    using Remove = BOOL(WINAPI *)(HHOOK);

    explicit KeyboardHookThread(HOOKPROC proc, Install install = InstallGlobal, Remove remove = UnhookWindowsHookEx)
        : proc_(proc), install_(install), remove_(remove)
    {
    }

    ~KeyboardHookThread()
    {
        Stop();
    }

    KeyboardHookThread(const KeyboardHookThread &) = delete;
    KeyboardHookThread &operator=(const KeyboardHookThread &) = delete;

    // 返回时钩子已经装好；装不上返回 false，不留线程。
    bool Start()
    {
        if (thread_.joinable())
            return true;
        std::promise<bool> installed;
        std::future<bool> result = installed.get_future();
        try
        {
            thread_ = std::thread([this, &installed] { Run(installed); });
        }
        catch (const std::system_error &)
        {
            return false;
        }
        if (result.get())
            return true;
        thread_.join();
        return false;
    }

    // 返回之后回调不会再运行，这时再读写回调用的状态才不会漏掉按键。不能在回调里调用。
    void Stop()
    {
        if (!thread_.joinable())
            return;
        PostThreadMessageW(GetThreadId(thread_.native_handle()), WM_QUIT, 0, 0);
        thread_.join();
    }

  private:
    static HHOOK InstallGlobal(HOOKPROC proc)
    {
        return SetWindowsHookExW(WH_KEYBOARD_LL, proc, GetModuleHandleW(nullptr), 0);
    }

    void Run(std::promise<bool> &installed)
    {
        MSG msg{};
        // 先建好消息队列，Start 返回后马上 Stop 也不会丢掉 WM_QUIT。
        PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
        const HHOOK hook = install_(proc_);
        // set_value 之后 Start 可能已经返回，installed 不能再用。
        installed.set_value(hook != nullptr);
        if (!hook)
            return;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            DispatchMessageW(&msg);
        remove_(hook);
    }

    HOOKPROC proc_;
    Install install_;
    Remove remove_;
    std::thread thread_;
};
