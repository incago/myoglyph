#pragma once
#include <stddef.h>
#include <stdint.h>

// FEB8 channel characteristic. Only accept a dynamic LE PSM.
static inline uint16_t band_psm(const uint8_t *value, size_t size) {
    return value && size==2 && value[1]==0 && value[0]>=128 ? value[0] : 0;
}
