#include "platform/win_autostart.h"

#include <windows.h>
#include <appmodel.h>

#include <string>
#include <thread>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>

namespace aum::win {

namespace {

constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"AIUsageMeter";
constexpr wchar_t kTaskId[] = L"AIUsageMeterStartup"; // Win/MSIX/Package.appxmanifest

std::wstring exePath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return std::wstring(buf, n);
}

// WinRT async calls are awaited on a worker thread: blocking the UI thread (an STA) on .get() is not allowed.
template <class F>
bool onWorker(F work) {
    bool result = false;
    std::thread([&] {
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            result = work();
        } catch (...) {
            result = false;
        }
        winrt::uninit_apartment();
    }).join();
    return result;
}

using winrt::Windows::ApplicationModel::StartupTask;
using winrt::Windows::ApplicationModel::StartupTaskState;

bool isOn(StartupTaskState s) {
    return s == StartupTaskState::Enabled || s == StartupTaskState::EnabledByPolicy;
}

} // namespace

bool isPackaged() {
    // Full-size buffer instead of a null probe (the probe logs ERROR_INSUFFICIENT_BUFFER to the debugger).
    wchar_t name[PACKAGE_FULL_NAME_MAX_LENGTH + 1] = {};
    UINT32 length = static_cast<UINT32>(std::size(name));
    return GetCurrentPackageFullName(&length, name) == ERROR_SUCCESS;
}

bool autoStartEnabled() {
    if (isPackaged()) {
        return onWorker([] { return isOn(StartupTask::GetAsync(kTaskId).get().State()); });
    }
    wchar_t buf[MAX_PATH * 2];
    DWORD size = sizeof buf;
    if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) {
        return false;
    }
    return std::wstring(buf).find(exePath()) != std::wstring::npos;
}

bool setAutoStart(bool enable) {
    if (isPackaged()) {
        return onWorker([enable] {
            auto task = StartupTask::GetAsync(kTaskId).get();
            if (!enable) {
                task.Disable();
                return true;
            }
            return isOn(task.RequestEnableAsync().get());
        });
    }
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    bool ok = true;
    if (enable) {
        std::wstring cmd = L"\"" + exePath() + L"\"";
        ok = RegSetValueExW(key, kRunValue, 0, REG_SZ, reinterpret_cast<const BYTE*>(cmd.c_str()),
                            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    } else {
        LONG r = RegDeleteValueW(key, kRunValue);
        ok = r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND;
    }
    RegCloseKey(key);
    return ok;
}

} // namespace aum::win
