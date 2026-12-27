#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {
    BAND_IDLE, BAND_SCAN, BAND_NONE, BAND_MULTIPLE, BAND_CONFIRM,
    BAND_CONNECT, BAND_SERVICE, BAND_PORT, BAND_CHANNEL, BAND_CLOSE,
    BAND_OK, BAND_TIMEOUT, BAND_NO_SERVICE, BAND_NO_PORT, BAND_NO_CHANNEL, BAND_ERROR
} band_state;

static inline bool band_busy(band_state state) {
    return state==BAND_SCAN || (state>=BAND_CONNECT && state<=BAND_CLOSE);
}
void band_probe_init(void);
void band_probe_reset(void);
band_state band_probe_read(void);
const char *band_probe_label(band_state state);
bool band_probe_start(uint8_t address_type, bool confirm);
#ifdef __cplusplus
}
#endif
