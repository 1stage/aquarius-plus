#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>
#include <string>

namespace CoreWorker {
class Sandbox {
public:
    Sandbox() = default;
    Sandbox(const Sandbox &) = delete;
    Sandbox &operator=(const Sandbox &) = delete;
    ~Sandbox();

    bool prepare(const std::filesystem::path &worker, const std::filesystem::path &dll);
    SECURITY_CAPABILITIES capabilities() const { return {sid, nullptr, 0, 0}; }
    const std::filesystem::path &directory() const { return folder; }
    const std::filesystem::path &executable() const { return stagedWorker; }
    const std::filesystem::path &plugin() const { return stagedPlugin; }
    std::wstring environment() const;

private:
    std::wstring name;
    PSID sid = nullptr;
    std::filesystem::path folder, stagedWorker, stagedPlugin;
};
}
