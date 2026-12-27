#pragma once
#include "gesture_mapper/mapping.hpp"
#include "nvs.h"
namespace bridge {
// Input enable state and band identity are deliberately never persisted here.
inline bool settings(Mapping &map, bool save) {
    nvs_handle_t db;
    if(nvs_open("glass5ide",save?NVS_READWRITE:NVS_READONLY,&db)!=ESP_OK) return false;
    auto tmp=map.ids;
    size_t n=tmp.size();
    bool ok;
    if(save) ok=nvs_set_blob(db,"mapping_v1",tmp.data(),n)==ESP_OK && nvs_commit(db)==ESP_OK;
    else {
        ok=nvs_get_blob(db,"mapping_v1",tmp.data(),&n)==ESP_OK && n==tmp.size();
        for(auto id:tmp) if(id>=std::size(actions)) ok=false;
        if(ok) map.ids=tmp;
    }
    nvs_close(db);
    return ok;
}
}
