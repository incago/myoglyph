#pragma once
#include "emg_processor/window.hpp"
#include <cstddef>
namespace bridge {
// Only the inner, already authenticated EMG application payload. Reject unknown formats.
// Reference for fields and endianness: Kinesis EMGReadings.swift, commit 5c78485.
inline bool decodeBatch(Format format, const uint8_t *data, size_t length, Packet &result) {
    if(!format.supported() || !data || length<263 || length>281) return false;
    size_t offset=0;
    auto varint=[&](uint64_t &value) {
        value=0;
        for(int shift=0;shift<=63 && offset<length;shift+=7) {
            uint8_t n=data[offset++];
            if(shift==63 && n>1) return false;
            value|=uint64_t(n&127)<<shift;
            if(!(n&128)) return shift==0 || n!=0;
        }
        return false;
    };
    Packet p{};
    unsigned seen=0;
    while(offset<length) {
        auto tag=data[offset++];
        if(tag==8 && !(seen&1)) {
            if(!varint(p.seq)) return false;
            seen|=1;
        } else if(tag==16 && !(seen&2)) {
            if(!varint(p.us)) return false;
            seen|=2;
        } else if(tag==26 && !(seen&4)) {
            uint64_t bytes;
            if(!varint(bytes) || bytes!=256 || length-offset<256) return false;
            for(auto &v:p.adc) {
                v=uint16_t(data[offset]) | (uint16_t(data[offset+1])<<8);
                offset+=2;
            }
            seen|=4;
        } else return false;
    }
    if(seen!=7) return false;
    result=p;
    return true;
}
}
