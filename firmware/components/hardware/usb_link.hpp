#pragma once
#include "device_config/usb.hpp"
#include "model_nvs.hpp"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include <new>
#include <cstdio>

namespace bridge::usb {
struct StorageNvs:models::ModelNvs {
    void select(unsigned mode) {
        static const char* names[]={"g5_m_real","g5_m_mock","g5_s_real","g5_s_mock","g5_e_real","g5_e_mock"};
        space=names[mode];
    }
    unsigned available() {
        nvs_stats_t stats{};
        return nvs_get_stats(nullptr,&stats)==ESP_OK?stats.available_entries:0;
    }
    bool load(Backlight& light) {
        nvs_handle_t h;
        if(nvs_open("glass5ide",NVS_READONLY,&h)!=ESP_OK) return false;
        uint16_t v=0;
        bool ok=nvs_get_u16(h,"screen_v1",&v)==ESP_OK && valid(v>>8,v&255);
        nvs_close(h);
        if(ok) { light.level=v>>8; light.seconds=v&255; }
        return ok;
    }
    bool save(unsigned level,unsigned seconds) {
        nvs_handle_t h;
        if(available()<260 || nvs_open("glass5ide",NVS_READWRITE,&h)!=ESP_OK) return false;
        bool ok=nvs_set_u16(h,"screen_v1",(level<<8)|seconds)==ESP_OK && nvs_commit(h)==ESP_OK;
        nvs_close(h);
        Backlight check;
        return ok && load(check) && check.level==level && check.seconds==seconds;
    }
};

struct Console:Permission {
    using DeviceLink=Link<StorageNvs>;
    DeviceLink* link=nullptr;
    StorageNvs store;
    void init(Backlight& light) {
        store.load(light);
        auto config=USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
        if(!usb_serial_jtag_is_driver_installed() && usb_serial_jtag_driver_install(&config)!=ESP_OK) return;
        usb_serial_jtag_vfs_use_driver();
        // One allocation for the lifetime of the main task. Preserve internal BLE RAM.
        if(auto memory=heap_caps_malloc(sizeof(DeviceLink),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT))
            link=new(memory) DeviceLink();
    }
    void poll(uint32_t now,bool connected,bool safe,bool toggle,Backlight& light) {
        if(!link) return;
        update(now,connected,safe,toggle);
        link->tick(now,connected,open);
        if(!connected) return;
        char bytes[192];
        int n=usb_serial_jtag_read_bytes(bytes,sizeof(bytes),0);
        for(int i=0;i<n;i++) {
            if(auto response=link->feed(bytes[i],now,store,light)) {
                std::printf("\n%s\n",response);
                std::fflush(stdout);
            }
        }
    }
};
}
