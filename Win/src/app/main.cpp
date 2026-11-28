// aum.exe: one binary, several modes (docs/02-architecture.md#một-binary-hai-chế-độ).
//   aum.exe                  widget (single instance)
//   aum.exe --status [--json]

#include "app/status_cli.h"
#include "config/config.h"
#include "platform/win_platform.h"
#include "ui/app_ui.h"

#include <windows.h>
#include <shellapi.h>

#include <string_view>
#include <vector>

using namespace aum;

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    LPWSTR* argvRaw = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::wstring_view> args(argvRaw + 1, argvRaw + argc);
    auto has = [&](std::wstring_view flag) {
        for (auto a : args) {
            if (a == flag) {
                return true;
            }
        }
        return false;
    };

    win::WinEnvironment env;
    win::WinHttpClient http;
    win::WinCredentialStore creds(env);
    win::ToolhelpProcessScanner procs;
    SystemClock clock;
    Platform platform{http, creds, procs, env, clock};

    auto cfg = loadConfig(env.configDir() / L"config.json").value_or(Config{});
    std::vector<std::unique_ptr<IProvider>> providers;
    if (cfg.claudeEnabled) {
        providers.push_back(makeClaudeProvider(platform));
    }
    if (cfg.codexEnabled) {
        providers.push_back(makeCodexProvider(platform));
    }
    UsageService service(platform, std::move(providers));

    int rc = 0;
    if (has(L"--help") || has(L"-h") || has(L"/?")) {
        app::printUsage();
    } else if (has(L"--status")) {
        rc = app::runStatus(service, has(L"--json"));
    } else {
        rc = ui::runApp(instance, service, env);
    }
    LocalFree(argvRaw);
    return rc;
}
