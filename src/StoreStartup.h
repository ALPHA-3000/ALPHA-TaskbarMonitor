// Starting with Windows for the version from the Microsoft Store. An app from the Store cannot use the Run key: Windows
// keeps such an entry inside the package, where nothing reads it. It has a "startup task" instead, which its manifest
// (store\AppxManifest.xml) declares and switches on.
#pragma once

#include <windows.h>
#include <appmodel.h>
#include <shellapi.h>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>

#include <functional>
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

// On a thread of its own, because the window thread must not wait for Windows Runtime calls.
inline bool ask(const std::function<bool(const StartupTask&)>& question)
{
    bool answer = false;
    std::thread([&] {
        try
        {
            winrt::init_apartment();
            answer = question(StartupTask::GetAsync(TASK).get());
        }
        catch (...)
        {
            // Without the task there is nothing to switch.
        }
    }).join();
    return answer;
}

inline bool on(StartupTaskState state) { return state == StartupTaskState::Enabled || state == StartupTaskState::EnabledByPolicy; }

inline bool isOn()
{
    return ask([](const StartupTask& task) { return on(task.State()); });
}

inline void set(bool wanted)
{
    const bool done = ask([&](const StartupTask& task) {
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
