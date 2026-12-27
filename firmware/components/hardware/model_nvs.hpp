#pragma once
#include "inference_engine/model_bank.hpp"
#include "nvs.h"

namespace bridge::models {
// Default namespace is reserved for diagnostic models. Never erase a partition to make room.
class ModelNvs {
protected:
    const char* space="g5_mock_m";
    static const char* key(unsigned slot) { return slot?"model_b":"model_a"; }
public:
    Read read(unsigned slot,uint8_t* out,unsigned& size) {
        nvs_handle_t handle;
        auto rc=nvs_open(space,NVS_READONLY,&handle);
        if(rc==ESP_ERR_NVS_NOT_FOUND) return Read::Empty;
        if(rc!=ESP_OK) return Read::Error;
        size_t n=capacity;
        rc=nvs_get_blob(handle,key(slot),out,&n);
        nvs_close(handle);
        if(rc==ESP_ERR_NVS_NOT_FOUND) return Read::Empty;
        if(rc==ESP_ERR_NVS_INVALID_LENGTH) return Read::Damaged;
        if(rc!=ESP_OK) return Read::Error;
        size=unsigned(n);
        return Read::Data;
    }
    bool write(unsigned slot,const uint8_t* data,unsigned size) {
        nvs_stats_t stats{};
        // Reserve headroom for settings, bonding and garbage collection.
        if(nvs_get_stats(nullptr,&stats)!=ESP_OK || stats.available_entries<256+(size+31)/32) return false;
        nvs_handle_t handle;
        if(nvs_open(space,NVS_READWRITE,&handle)!=ESP_OK) return false;
        const bool ok=nvs_set_blob(handle,key(slot),data,size)==ESP_OK && nvs_commit(handle)==ESP_OK;
        nvs_close(handle);
        return ok;
    }
};
}
