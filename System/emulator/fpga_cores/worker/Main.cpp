#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include "../CorePlugin.h"
#include "Protocol.h"
#include <cstdlib>

namespace {
using namespace CoreWorker;

Channel *channel;
HANDLE requestEvent;
HANDLE responseEvent;

void reply(Response response) {
    channel->response = response;
    SetEvent(responseEvent);
}

uint8_t uartRead(int control) {
    channel->uartControl = control != 0;
    reply(Response::uartRead);
    return WaitForSingleObject(requestEvent, INFINITE) == WAIT_OBJECT_0 ? channel->uartValue : 0;
}

void uartWrite(int control, uint8_t value) {
    channel->uartControl = control != 0;
    channel->uartValue = value;
    reply(Response::uartWrite);
    WaitForSingleObject(requestEvent, INFINITE);
}

const AqplusCoreHost host{uartRead, uartWrite};

bool runCommand(const AqplusCorePlugin &api, void *core) {
    switch (channel->command) {
        case Command::reset:
            api.reset(core, channel->enabled);
            return true;
        case Command::emulateFrame:
            if (channel->count > maxAudioFrames)
                return false;
            api.emulate_frame(core, channel->enabled ? channel->audio : nullptr, channel->count);
            return true;
        case Command::videoSize:
            api.get_video_size(core, &channel->width, &channel->height);
            return validVideoSize(channel->width, channel->height);
        case Command::pixels: {
            int width = 0;
            int height = 0;
            api.get_video_size(core, &width, &height);
            if (!validVideoSize(width, height) || width != channel->width || height != channel->height)
                return false;
            api.get_pixels(core, channel->video, width * sizeof(channel->video[0]));
            return true;
        }
        case Command::spiSelect:
            api.spi_select(core, channel->enabled);
            return true;
        case Command::spiWrite:
            if (channel->count > maxSpiBytes)
                return false;
            api.spi_write(core, channel->spi, channel->count);
            return true;
        case Command::spiRead:
            if (channel->count > maxSpiBytes)
                return false;
            api.spi_read(core, channel->spi, channel->count);
            return true;
        case Command::stop:
            break;
    }
    return false;
}

HANDLE readHandle(const wchar_t *value) {
    wchar_t *end = nullptr;
    const auto number = wcstoull(value, &end, 10);
    return end != value && *end == '\0' ? reinterpret_cast<HANDLE>(static_cast<uintptr_t>(number)) : nullptr;
}

bool isAppContainer() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    DWORD value = 0;
    DWORD size = 0;
    const bool ok = GetTokenInformation(token, TokenIsAppContainer, &value, sizeof(value), &size) && value != 0;
    CloseHandle(token);
    return ok;
}
}

int wmain(int argc, wchar_t *argv[]) {
    if (argc != 5 || !isAppContainer())
        return 1;

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    const auto mapping = readHandle(argv[1]);
    requestEvent = readHandle(argv[2]);
    responseEvent = readHandle(argv[3]);
    if (!mapping || !requestEvent || !responseEvent)
        return 1;

    channel = static_cast<Channel *>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Channel)));
    if (!channel || channel->version != protocolVersion)
        return 1;

    const auto dll = LoadLibraryExW(argv[4], nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    const auto entry = dll ? reinterpret_cast<AqplusGetCorePlugin>(GetProcAddress(dll, AQPLUS_CORE_PLUGIN_ENTRY)) : nullptr;
    const auto api = entry ? entry(AQPLUS_CORE_PLUGIN_ABI) : nullptr;
    if (!api || api->abi_version != AQPLUS_CORE_PLUGIN_ABI || !api->create || !api->destroy ||
        !api->reset || !api->emulate_frame || !api->get_video_size || !api->get_pixels ||
        !api->spi_select || !api->spi_write || !api->spi_read) {
        reply(Response::rejected);
        return 1;
    }

    const auto core = api->create(&host);
    if (!core) {
        reply(Response::rejected);
        return 1;
    }
    reply(Response::complete);

    while (WaitForSingleObject(requestEvent, INFINITE) == WAIT_OBJECT_0) {
        if (channel->command == Command::stop)
            break;
        reply(runCommand(*api, core) ? Response::complete : Response::rejected);
    }

    api->destroy(core);
    FreeLibrary(dll);
    UnmapViewOfFile(channel);
    return 0;
}
