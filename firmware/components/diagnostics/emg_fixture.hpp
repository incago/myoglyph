#pragma once
#include "emg_processor/activity.hpp"

// Deterministic artificial signals for offline diagnostics only. Never a HID source.
namespace bridge::fixture {
enum class Pattern { Writing, Rest, Gap, Clip, Stuck, Sustained };
inline constexpr unsigned packets=512;
inline constexpr Format format{2048,8,16,16,0};

inline uint64_t timeUs(uint64_t seq) { return seq*1000000/128; }
inline int noise(uint32_t i,int amplitude) {
    uint32_t x=i*747796405u+2891336453u;
    x=((x>>((x>>28)+4))^x)*277803737u;
    return int((x^(x>>22))%(2*amplitude+1))-amplitude;
}
inline Packet quiet(uint64_t seq) {
    Packet p{seq,timeUs(seq),{}};
    for(unsigned i=0;i<128;i++) p.adc[i]=32768+noise(uint32_t(seq)*128+i,6);
    return p;
}

// Ground truth in packet indices: [96,136), [210,264), [350,412).
// Include a two-packet spike and a four-packet pause inside the third burst.
inline Packet signal(unsigned n,Pattern mode,unsigned interference=60) {
    Packet p=quiet(n);
    unsigned mask=0;
    if(mode==Pattern::Sustained) mask=n>=96 && n<340 ? 1 : 0;
    else if(mode!=Pattern::Rest) {
        if(n>=96 && n<136) mask=2;
        if(n>=210 && n<264) mask=0x28;
        if(n>=350 && n<412 && !(n>=380 && n<384)) mask=1;
        if(n==170 || n==171) mask=4;
    }
    for(unsigned t=0;t<16;t++) {
        float phase=6.28318530718f*float((n*16+t)%2048)/2048;
        int hum=int(80*std::sin(3*phase)+45*std::sin(interference*phase));
        for(unsigned c=0;c<8;c++) {
            unsigned i=t*8+c;
            int burst=(mask&(1u<<c)) ? noise(120000+n*128+i,180) : 0;
            p.adc[i]=p.adc[i]+hum+burst;
            if(mode==Pattern::Clip && n==230 && c==3) p.adc[i]=65535;
            if(mode==Pattern::Stuck && n>=222 && n<232 && c==5) p.adc[i]=32768;
        }
    }
    return p;
}
}
