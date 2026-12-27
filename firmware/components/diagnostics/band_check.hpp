#pragma once
#include "neural_band/stream.hpp"

namespace bridge {
// Built only into diagnostics. Use an isolated session with a counting sink.
inline bool bandSelfTest() {
    struct Counter final : band::Listener {
        unsigned taps=0;
        void gesture(Gesture g,band::Stamp,uint32_t) override {
            if(g==Gesture::Index) ++taps;
        }
    } counter;
    BandLink link;
    band::Stream rx(link,counter);
    link.scan();
    const auto id=link.epoch;
    if(!link.found() || !link.select(true) || !link.connected(id) ||
       !link.authenticated(id,true) || !rx.begin(id,0).size || link.ready()) return false;
    static constexpr uint8_t input[]={
        0x80,16,0,5,2,0,3,0x15,8,3,16,1,42,6,24,1,48,1,64,1,
        0x80,12,0,11,2,0,2,13,8,1,16,1,24,2,32,3,
        0,8,0,11,8,1,16,1,24,2,32,3
    };
    if(!rx.receive(id,{input,3},1) || !rx.receive(id,{input+3,sizeof(input)-3},2) ||
       !link.ready() || counter.taps!=1 || rx.stats.duplicates!=1) return false;
    link.lost(3);
    return !rx.receive(id,{input,sizeof(input)},4);
}
}
