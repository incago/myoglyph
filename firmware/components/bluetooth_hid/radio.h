#pragma once
#include <stdbool.h>
#include "hardware/band_probe.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint32_t generation, pin;
    uint8_t reports;
    bool ready, pairing, connected, failed, authenticated;
    band_state band;
} radio_status;
int radio_init(void);
radio_status radio_read(void);
int radio_pair(void);
int radio_probe(bool confirm);
void radio_battery(uint8_t level);
bool radio_send(uint32_t generation, uint8_t report, const uint8_t *bytes, uint8_t length);
#ifdef __cplusplus
}
#endif
