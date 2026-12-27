#pragma once
#include "diagnostics/stroke_fixture.hpp"

namespace bridge::demo {
inline void writerStyle(Packet& p,unsigned style,unsigned i,unsigned duration,unsigned seed) {
    if(style) {
        // Synthetic co-activation: each writer recruits a different
        // neighbouring channel and favours one phase of the stroke.
        const auto raw=p.adc;
        unsigned shift=style==1?1:7;
        int spill=44+fixture::noise(seed,4);
        for(unsigned k=0;k<128;k++) {
            int other=raw[k/8*8+(k+8-shift)%8];
            int gain=((i*2<duration)==(style==1))?115:80;
            int value=(int(raw[k])-32768)*(100-spill)+(other-32768)*spill;
            p.adc[k]=uint16_t(32768+value*gain/10000);
        }
    }
}
}
