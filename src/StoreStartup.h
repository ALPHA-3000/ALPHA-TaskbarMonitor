// Starting with Windows for the version from the Microsoft Store. An app from the Store cannot use the Run key: Windows
// keeps such an entry inside the package, where nothing reads it. It has a "startup task" instead, which its manifest
// (store\AppxManifest.xml) declares and switches on.
#pragma once

#include <windows.h>
#include <appmodel.h>
#include <combaseapi.h>
#include <shellapi.h>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>

#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <thread>

namespace StoreStartup
{
using winrt::Windows::ApplicationModel::StartupTask;
using winrt::Windows::ApplicationModel::StartupTaskState;

constexpr wchar_t TASK[] = L"Startup"; // The TaskId in the manifest.

// True for the version from the Store.
inline bool available()
{
    static const bool packaged = [] {
        UINT32 length = 0;
        return GetCurrentPackageFullName(&length, nullptr) != APPMODEL_ERROR_NO_PACKAGE;
    }();
    return packaged;
}

// The Store closes a running program to update it. Windows then starts it again, but only when it has asked for that. After
// a restart of the PC, the startup task does it, and a second start would open the tooltip.
inline void comeBackAfterUpdate()
{
    if (available())
        RegisterApplicationRestart(nullptr, RESTART_NO_CRASH | RESTART_NO_HANG | RESTART_NO_REBOOT);
}

// On a thread of its own and with a time limit: the window thread belongs to the taskbar and must never wait for long.
inline bool ask(std::function<bool(const StartupTask&)> question)
{
    // Keeps the Windows Runtime loaded. Otherwise it goes away with the thread of the first question, and the second one,
    // which uses the same remembered objects, hangs.
    static const HRESULT loaded = [] {
        CO_MTA_USAGE_COOKIE cookie{};
        return CoIncrementMTAUsage(&cookie);
    }();
    if (FAILED(loaded))
        return false;
    const auto answer = std::make_shared<std::promise<bool>>();
    auto result = answer->get_future();
    std::thread([question = std::move(question), answer] {
        bool value = false;
        try
        {
            value = question(StartupTask::GetAsync(TASK).get());
        }
        catch (...)
        {
            // Without the task there is nothing to switch.
        }
        answer->set_value(value);
    }).detach();
    return result.wait_for(std::chrono::seconds(3)) == std::future_status::ready && result.get();
}

inline bool on(StartupTaskState state) { return state == StartupTaskState::Enabled || state == StartupTaskState::EnabledByPolicy; }

inline bool isOn()
{
    return ask([](const StartupTask& task) { return on(task.State()); });
}

inline void set(bool wanted)
{
    const bool done = ask([wanted](const StartupTask& task) {
        if (wanted)
            return on(task.RequestEnableAsync().get());
        task.Disable();
        return true;
    });
    // Once somebody has switched it off in the settings of Windows, only they can switch it on again, and only there.
    if (!done)
        ShellExecuteW(nullptr, L"open", L"ms-settings:startupapps", nullptr, nullptr, SW_SHOWNORMAL);
}
} // namespace StoreStartup
