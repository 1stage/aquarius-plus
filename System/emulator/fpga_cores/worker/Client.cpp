#include "EmuState.h"
#include "UartProtocol.h"
#include "Protocol.h"
#include "Sandbox.h"

#include <SDL.h>
#include <atomic>
#include <cstddef>
#include <filesystem>
#include <type_traits>

namespace {
using namespace CoreWorker;

struct CloseHandleDeleter {
    void operator()(void *handle) const { CloseHandle(handle); }
};
struct UnmapViewDeleter {
    void operator()(Channel *view) const { UnmapViewOfFile(view); }
};
using Handle = std::unique_ptr<void, CloseHandleDeleter>;
using View = std::unique_ptr<Channel, UnmapViewDeleter>;

enum class Failure { none, exited, timedOut, rejected };

bool startupFailure(const char *stage, DWORD code) {
    SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Core worker %s failed (0x%08lx)", stage, static_cast<unsigned long>(code));
    return false;
}

class WorkerEmuState final : public EmuState {
public:
    explicit WorkerEmuState(const std::string &startingDirectory)
        : uart(UartProtocol::createForCoreWorker(startingDirectory)) {}

    ~WorkerEmuState() override {
        if (process && failure == Failure::none) {
            channel->command = Command::stop;
            SetEvent(requestEvent.get());
            WaitForSingleObject(process.get(), 150);
        }
        // Closing the job also ends a worker stuck in its destructor.
        job.reset();
        if (process)
            WaitForSingleObject(process.get(), 1000);
    }

    bool start(const std::filesystem::path &dll) {
        SECURITY_ATTRIBUTES inherited{sizeof(inherited), nullptr, TRUE};
        mapping.reset(CreateFileMappingW(INVALID_HANDLE_VALUE, &inherited, PAGE_READWRITE, 0, sizeof(Channel), nullptr));
        requestEvent.reset(CreateEventW(&inherited, FALSE, FALSE, nullptr));
        responseEvent.reset(CreateEventW(&inherited, FALSE, FALSE, nullptr));
        job.reset(CreateJobObjectW(nullptr, nullptr));
        if (!mapping || !requestEvent || !responseEvent || !job)
            return false;

        channel.reset(static_cast<Channel *>(MapViewOfFile(mapping.get(), FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Channel))));
        if (!channel)
            return false;
        channel->version = protocolVersion;

        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS;
        limits.BasicLimitInformation.ActiveProcessLimit = 1;
        if (!SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
            return false;

        std::unique_ptr<char, decltype(&SDL_free)> basePath(SDL_GetBasePath(), SDL_free);
        if (!basePath)
            return false;
        if (!sandbox.prepare(std::filesystem::u8path(basePath.get()) / L"aqplus-core-worker.exe", dll))
            return startupFailure("AppContainer profile or staging", GetLastError());
        const auto &exe = sandbox.executable();
        auto environment = sandbox.environment();
        if (environment.empty())
            return false;
        std::wstring args = L"\"" + exe.wstring() + L"\"";
        HANDLE handles[] = {mapping.get(), requestEvent.get(), responseEvent.get()};
        for (auto handle : handles)
            args += L" " + std::to_wstring(reinterpret_cast<uintptr_t>(handle));
        args += L" \"" + sandbox.plugin().wstring() + L"\"";

        constexpr DWORD attributeCount = 2;
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, attributeCount, 0, &size);
        std::vector<std::max_align_t> attributeStorage((size + sizeof(std::max_align_t) - 1) / sizeof(std::max_align_t));
        auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeStorage.data());
        if (!InitializeProcThreadAttributeList(attributes, attributeCount, 0, &size))
            return false;
        std::unique_ptr<std::remove_pointer_t<LPPROC_THREAD_ATTRIBUTE_LIST>, decltype(&DeleteProcThreadAttributeList)>
            attributeList(attributes, DeleteProcThreadAttributeList);
        if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), nullptr, nullptr))
            return false;
        auto capabilities = sandbox.capabilities();
        if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_SECURITY_CAPABILITIES,
                                       &capabilities, sizeof(capabilities), nullptr, nullptr))
            return startupFailure("AppContainer attribute", GetLastError());

        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.lpAttributeList = attributes;
        PROCESS_INFORMATION child{};
        if (!CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT,
                            environment.data(), sandbox.directory().c_str(),
                            &startup.StartupInfo, &child))
            return startupFailure("CreateProcess", GetLastError());

        process.reset(child.hProcess);
        Handle thread(child.hThread);
        if (!AssignProcessToJobObject(job.get(), process.get()) || ResumeThread(thread.get()) == static_cast<DWORD>(-1)) {
            TerminateProcess(process.get(), 1);
            failure = Failure::exited;
            return false;
        }

        if (!awaitReply(5000)) {
            DWORD code = 0;
            GetExitCodeProcess(process.get(), &code);
            return startupFailure("initial handshake", code);
        }
        return true;
    }

    const char *coreFailure() const override {
        switch (failure.load()) {
            case Failure::exited: return "The emulator plugin worker exited.";
            case Failure::timedOut: return "The emulator plugin stopped responding.";
            case Failure::rejected: return "The emulator plugin rejected a command.";
            default: return nullptr;
        }
    }

    void reset(bool cold) override {
        call(Command::reset, [cold](Channel &data) { data.enabled = cold; });
    }

    void emulateFrame(int16_t *audio, unsigned frames) override {
        if (frames > maxAudioFrames) {
            fail(Failure::rejected);
            return;
        }
        call(Command::emulateFrame, [=](Channel &data) {
            data.enabled = audio != nullptr;
            data.count = frames;
        }, [=](const Channel &data) {
            if (audio)
                memcpy(audio, data.audio, frames * 2 * sizeof(*audio));
        });
    }

    void getVideoSize(int &width, int &height) override {
        call(Command::videoSize, {}, [this](const Channel &data) {
            if (!validVideoSize(data.width, data.height)) {
                fail(Failure::rejected);
                return;
            }
            videoWidth = data.width;
            videoHeight = data.height;
        });
        width = videoWidth;
        height = videoHeight;
    }

    void getPixels(void *pixels, int pitch) override {
        const int width = videoWidth;
        const int height = videoHeight;
        const int rowBytes = width * sizeof(uint32_t);
        if (!pixels || pitch < rowBytes)
            return;
        call(Command::pixels, [=](Channel &data) {
            data.width = width;
            data.height = height;
        }, [=](const Channel &data) {
            auto output = static_cast<uint8_t *>(pixels);
            for (int row = 0; row < height; row++)
                memcpy(output + row * pitch, data.video + row * width, rowBytes);
        });
    }

    void spiSel(bool enabled) override {
        call(Command::spiSelect, [enabled](Channel &data) { data.enabled = enabled; });
    }

    void spiTx(const void *buffer, size_t size) override {
        if (size > maxSpiBytes) {
            fail(Failure::rejected);
            return;
        }
        call(Command::spiWrite, [=](Channel &data) {
            data.count = static_cast<uint32_t>(size);
            if (size != 0)
                memcpy(data.spi, buffer, size);
        });
    }

    void spiRx(void *buffer, size_t size) override {
        if (size == 0)
            return;
        memset(buffer, 0, size);
        if (size > maxSpiBytes) {
            fail(Failure::rejected);
            return;
        }
        call(Command::spiRead, [=](Channel &data) { data.count = static_cast<uint32_t>(size); },
            [=](const Channel &data) { memcpy(buffer, data.spi, size); });
    }

    void dbgMenu() override {}
    void dbgWindows() override {}

private:
    Sandbox sandbox;
    std::unique_ptr<UartProtocol> uart;
    Handle mapping, requestEvent, responseEvent, process, job;
    View channel;
    std::mutex transportMutex;
    std::atomic<Failure> failure{Failure::none};
    int videoWidth = 640;
    int videoHeight = 480;

    bool fail(Failure reason) {
        Failure expected = Failure::none;
        if (failure.compare_exchange_strong(expected, reason))
            TerminateJobObject(job.get(), 1);
        return false;
    }

    bool awaitReply(DWORD timeout) {
        const auto deadline = GetTickCount64() + timeout;
        HANDLE handles[] = {responseEvent.get(), process.get()};
        while (true) {
            const auto now = GetTickCount64();
            if (now >= deadline)
                return fail(Failure::timedOut);
            switch (WaitForMultipleObjects(2, handles, FALSE, static_cast<DWORD>(deadline - now))) {
                case WAIT_OBJECT_0: break;
                case WAIT_TIMEOUT: return fail(Failure::timedOut);
                default: return fail(Failure::exited);
            }
            switch (channel->response) {
                case Response::complete:
                    return true;
                case Response::uartRead: {
                    channel->uartValue = channel->uartControl ? uart->readCtrl() : uart->readData();
                    break;
                }
                case Response::uartWrite: {
                    if (channel->uartControl)
                        uart->writeCtrl(channel->uartValue);
                    else
                        uart->writeData(channel->uartValue);
                    break;
                }
                default: return fail(Failure::rejected);
            }
            if (!SetEvent(requestEvent.get()))
                return fail(Failure::exited);
        }
    }

    void call(Command command, const std::function<void(Channel &)> &write,
              const std::function<void(const Channel &)> &read = {}) {
        std::lock_guard lock(transportMutex);
        if (failure != Failure::none)
            return;
        channel->command = command;
        if (write)
            write(*channel);
        if (!SetEvent(requestEvent.get())) {
            fail(Failure::exited);
            return;
        }
        if (awaitReply(2000) && read)
            read(*channel);
    }
};
}

std::shared_ptr<EmuState> startCoreWorker(const std::filesystem::path &dll, const std::string &startingDirectory) {
    auto state = std::make_shared<WorkerEmuState>(startingDirectory);
    return state->start(dll) ? state : nullptr;
}
