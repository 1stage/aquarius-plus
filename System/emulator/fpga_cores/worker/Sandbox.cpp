#include "Sandbox.h"

#include <objbase.h>
#include <sddl.h>
#include <userenv.h>

namespace CoreWorker {
Sandbox::~Sandbox() {
    if (sid) {
        FreeSid(sid);
        const auto result = DeleteAppContainerProfile(name.c_str());
        if (FAILED(result))
            OutputDebugStringW(L"Aquarius+: could not remove the core worker's temporary AppContainer profile.\n");
    }
}

bool Sandbox::prepare(const std::filesystem::path &worker, const std::filesystem::path &dll) {
    GUID guid;
    wchar_t guidText[39];
    if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid, guidText, 39))
        return false;

    name = L"AquariusPlus.CoreWorker." + std::wstring(guidText + 1, 36);
    const auto profileResult = CreateAppContainerProfile(name.c_str(), L"Aquarius+ core worker",
                                                         L"Temporary profile for a single core worker", nullptr, 0, &sid);
    if (FAILED(profileResult)) {
        SetLastError(profileResult);
        return false;
    }

    PWSTR sidText = nullptr;
    if (!ConvertSidToStringSidW(sid, &sidText))
        return false;
    PWSTR path = nullptr;
    const auto result = GetAppContainerFolderPath(sidText, &path);
    LocalFree(sidText);
    if (FAILED(result)) {
        SetLastError(result);
        return false;
    }
    folder = path;
    CoTaskMemFree(path);

    std::error_code error;
    std::filesystem::create_directories(folder, error);
    if (error)
        return false;
    stagedWorker = folder / worker.filename();
    stagedPlugin = folder / dll.filename();
    return CopyFileW(worker.c_str(), stagedWorker.c_str(), TRUE) &&
           CopyFileW(dll.c_str(), stagedPlugin.c_str(), TRUE);
}

std::wstring Sandbox::environment() const {
    // Windows derives container paths from the standard user environment.
    // Pass only those operating-system variables, in case-insensitive order.
    const wchar_t *names[] = {L"APPDATA", L"HOMEDRIVE", L"HOMEPATH", L"LOCALAPPDATA", L"SystemDrive",
                              L"SystemRoot", L"TEMP", L"TMP", L"USERPROFILE", L"windir"};
    std::wstring environment;
    for (const auto name : names) {
        const auto length = GetEnvironmentVariableW(name, nullptr, 0);
        if (!length)
            continue;
        std::wstring value(length, L'\0');
        const auto copied = GetEnvironmentVariableW(name, value.data(), length);
        if (!copied || copied >= length)
            return {};
        environment += name;
        environment += L'=';
        environment.append(value.data(), copied);
        environment += L'\0';
    }
    environment += L'\0';
    return environment;
}
}
