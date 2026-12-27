#ifndef AQPLUS_CORE_PLUGIN_H
#define AQPLUS_CORE_PLUGIN_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define AQPLUS_CORE_PLUGIN_ABI 1u
#define AQPLUS_CORE_PLUGIN_ENTRY "aqplus_get_core_plugin"

typedef struct AqplusCoreHost {
    uint8_t (*uart_read)(int control);
    void (*uart_write)(int control, uint8_t value);
} AqplusCoreHost;

typedef struct AqplusCorePlugin {
    uint32_t abi_version;
    void *(*create)(const AqplusCoreHost *host);
    void (*destroy)(void *core);
    void (*reset)(void *core, int cold);
    void (*emulate_frame)(void *core, int16_t *stereo_samples, unsigned frame_count);
    void (*get_video_size)(void *core, int *width, int *height);
    void (*get_pixels)(void *core, void *abgr_pixels, int pitch_bytes);
    void (*spi_select)(void *core, int selected);
    void (*spi_write)(void *core, const void *data, size_t size);
    void (*spi_read)(void *core, void *data, size_t size);
} AqplusCorePlugin;

typedef const AqplusCorePlugin *(*AqplusGetCorePlugin)(uint32_t host_abi);

#ifdef __cplusplus
}
#endif

#endif
