#pragma once
#include "emg_fixture.hpp"

namespace bridge::fixture {
// Synthetic only. Two successive channel bursts encode a basic jamo.
// The decoder receives ADC packets only, never the label or duration.
inline Packet pairStroke(uint64_t seq,unsigned id,unsigned position,unsigned duration,uint32_t seed) {
    auto p=quiet(seq);
    if(id>=56 || position>=duration) return p;
    const unsigned first=id%8,second=(first+1+id/8)%8;
    for(unsigned t=0;t<16;t++) {
        const unsigned n=position*16+t;
        for(unsigned ch=0;ch<8;ch++) {
            const bool strong=ch==(n<duration*8?first:second);
            const int amplitude=strong?200+noise(seed+ch,30):5;
            const unsigned i=t*8+ch;
            p.adc[i]+=noise(seed*271+n*8+ch,amplitude);
        }
    }
    return p;
}
inline Packet stroke(uint64_t seq,unsigned id,unsigned position,unsigned duration,uint32_t seed) {
    return id<24?pairStroke(seq,id,position,duration,seed):quiet(seq);
}
inline Packet english(uint64_t seq,unsigned id,unsigned position,unsigned duration,uint32_t seed) {
    return id<46?pairStroke(seq,(id*17+9)%56,position,duration,seed):quiet(seq);
}
}
