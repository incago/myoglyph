#pragma once
#include "bluetooth_hid/radio.h"
#include <cstdio>

namespace bridge {
// Versioned, numeric allowlist. No device IDs, PINs, keys, drafts or sensor data.
struct Health {
    unsigned diagnostic=0, checks=0, emgMax=0, cnnUs=0, tcnUs=0, labels=0;
    int slot=-1;
    unsigned damaged=0, storageError=0;
    enum Check : unsigned { DataX=1, Emg=2, Profile=4, Continuous=8, Cnn=16, Tcn=32, Alignment=64 };
    int format(char* out,size_t size,uint32_t now,const radio_status& link,int charge,
               unsigned heap,unsigned minimum,unsigned external,unsigned stack,bool armed,
               unsigned errors) const {
        return std::snprintf(out,size,
            "G5D1 ms=%u diag=%u power=%d heap=%u min=%u psram=%u stack=%u "
            "ble=%u host=%u secure=%u hid=%u failed=%u band=%u armed=%u errors=%u "
            "checks=%u emg=%u cnn=%u tcn=%u labels=%u slot=%d damage=%u io=%u",
            unsigned(now),diagnostic,charge,heap,minimum,external,stack,
            unsigned(link.ready),unsigned(link.connected),unsigned(link.authenticated),
            unsigned(link.reports),unsigned(link.failed),unsigned(link.band),unsigned(armed),
            errors,checks,emgMax,cnnUs,tcnUs,labels,slot,damaged,storageError);
    }
};
}
