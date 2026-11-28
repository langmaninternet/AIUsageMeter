#include "platform/win_platform.h"
#include "platform/win_util.h"
#include "util/file.h"

#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <winternl.h>

#include <algorithm>
#include <cwctype>

namespace aum::win {

namespace {

std::filesystem::path knownFolder(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::filesystem::path out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &p))) {
        out = p;
    }
    CoTaskMemFree(p);
    return out;
}

std::wstring lower(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return s;
}

struct CompiledQuery {
    std::vector<std::wstring> exeNames;
    std::vector<std::wstring> pathExcludes;
    std::vector<std::wstring> nodeMarkers;
};

std::wstring imagePath(HANDLE process) {
    wchar_t buf[MAX_PATH * 2];
    DWORD size = static_cast<DWORD>(std::size(buf));
    if (QueryFullProcessImageNameW(process, 0, buf, &size)) {
        return std::wstring(buf, size);
    }
    return {};
}

// Command line of another process via NtQueryInformationProcess(ProcessCommandLineInformation), Win 8.1+.
std::wstring commandLine(HANDLE process) {
    using NtQip = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    static auto fn = reinterpret_cast<NtQip>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
    if (!fn) {
        return {};
    }
    constexpr ULONG kProcessCommandLineInformation = 60;
    ULONG len = 0;
    fn(process, kProcessCommandLineInformation, nullptr, 0, &len);
    if (len == 0 || len > (1u << 20)) {
        return {};
    }
    std::vector<unsigned char> buf(len);
    if (fn(process, kProcessCommandLineInformation, buf.data(), len, &len) < 0) {
        return {};
    }
    auto* us = reinterpret_cast<UNICODE_STRING*>(buf.data());
    return std::wstring(us->Buffer, us->Length / sizeof(wchar_t));
}

} // namespace

// ---------------------------------------------------------------- WinEnvironment

WinEnvironment::WinEnvironment() {
    m_home = knownFolder(FOLDERID_Profile);
    m_config = knownFolder(FOLDERID_RoamingAppData) / L"AIUsageMeter";
    m_data = knownFolder(FOLDERID_LocalAppData) / L"AIUsageMeter";
}

std::string WinEnvironment::getEnv(const char* name) const {
    std::wstring wname = widen(name);
    DWORD n = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
    if (n == 0) {
        return {};
    }
    std::wstring v(n, L'\0');
    n = GetEnvironmentVariableW(wname.c_str(), v.data(), n);
    v.resize(n);
    return narrow(v);
}

// ---------------------------------------------------------------- WinCredentialStore

Result<std::string> WinCredentialStore::read(CredentialId id) {
    switch (id) {
    case CredentialId::ClaudeOauth: {
        auto content = fileutil::readFile(claudeDir(m_env) / L".credentials.json", 1u << 20);
        if (!content) {
            return fail(ErrorCode::NotAuthenticated, "Claude Code credential file not found");
        }
        return content;
    }
    case CredentialId::CodexAuth: {
        auto content = fileutil::readFile(codexHome(m_env) / L"auth.json", 1u << 20);
        if (!content) {
            return fail(ErrorCode::NotAuthenticated, "Codex auth file not found");
        }
        return content;
    }
    }
    return fail(ErrorCode::Unsupported, "unknown credential");
}

// ---------------------------------------------------------------- ToolhelpProcessScanner

std::vector<int> ToolhelpProcessScanner::count(std::span<const ProcessQuery> queries) {
    std::vector<int> counts(queries.size(), 0);
    std::vector<CompiledQuery> qs;
    bool wantNode = false;
    for (const auto& q : queries) {
        CompiledQuery c;
        for (const auto& s : q.exeNames) {
            c.exeNames.push_back(lower(widen(s)));
        }
        for (const auto& s : q.pathExcludes) {
            c.pathExcludes.push_back(lower(widen(s)));
        }
        for (const auto& s : q.nodeCmdlineMarker) {
            c.nodeMarkers.push_back(lower(widen(s)));
        }
        wantNode |= !c.nodeMarkers.empty();
        qs.push_back(std::move(c));
    }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return counts;
    }
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
        std::wstring name = lower(pe.szExeFile);
        bool isNode = name == L"node.exe";
        if (isNode && !wantNode) {
            continue;
        }
        std::wstring path;
        std::wstring cmd;
        bool pathLoaded = false, cmdLoaded = false;
        auto load = [&](bool needCmd) {
            if (pathLoaded && (!needCmd || cmdLoaded)) {
                return;
            }
            DWORD access = PROCESS_QUERY_LIMITED_INFORMATION;
            HANDLE h = OpenProcess(access, FALSE, pe.th32ProcessID);
            if (!h) {
                pathLoaded = cmdLoaded = true;
                return;
            }
            if (!pathLoaded) {
                path = lower(imagePath(h));
                pathLoaded = true;
            }
            if (needCmd && !cmdLoaded) {
                cmd = lower(commandLine(h));
                cmdLoaded = true;
            }
            CloseHandle(h);
        };
        for (std::size_t i = 0; i < qs.size(); ++i) {
            const auto& q = qs[i];
            if (isNode) {
                if (q.nodeMarkers.empty()) {
                    continue;
                }
                load(true);
                for (const auto& m : q.nodeMarkers) {
                    if (cmd.find(m) != std::wstring::npos) {
                        ++counts[i];
                        break;
                    }
                }
                continue;
            }
            if (std::find(q.exeNames.begin(), q.exeNames.end(), name) == q.exeNames.end()) {
                continue;
            }
            bool excluded = false;
            if (!q.pathExcludes.empty()) {
                load(false);
                for (const auto& ex : q.pathExcludes) {
                    excluded |= path.find(ex) != std::wstring::npos;
                }
            }
            if (!excluded) {
                ++counts[i];
            }
        }
    }
    CloseHandle(snap);
    return counts;
}

} // namespace aum::win
