#pragma once
#include "diagnostics/stroke_fixture.hpp"

namespace bridge::fixture {
// Host-only synthetic profiles. Vary the handoff time, crossfade, gain and
// release envelope independently. Do not send parameters to the decoder.
enum class Shape { Regular, Skew, Overlap, Mixed, NoFade };
inline Packet irregular(uint64_t seq,unsigned id,unsigned pos,unsigned length,uint32_t seed,Shape shape) {
    if(shape==Shape::Regular || id>=24 || pos>=length) return stroke(seq,id,pos,length,seed);
    auto p=quiet(seq);
    const int split=shape==Shape::Overlap?50:50+(seed&1?1:-1)*(15+noise(seed+11,5));
    const int width=shape==Shape::Skew?0:12+noise(seed+92,4);
    const int release=18+noise(seed+45,4);
    const unsigned first=id%8,second=(first+1+id/8)%8;
    for(unsigned t=0;t<16;t++) {
        const unsigned n=pos*16+t;
        const int x=int(1000*n/(length*16));
        const int mix=width?std::clamp(50+(x-10*split)*5/width,0,100):int(x>=10*split)*100;
        const int envelope=shape==Shape::NoFade?100:std::min(100,18+8*(1000-x)/release);
        for(unsigned c=0;c<8;c++) {
            const int weight=c==first?100-mix:c==second?mix:0;
            const int gain=205+noise(seed*29+c,30)+noise(seed+n/64,12);
            const int amplitude=5+gain*weight*envelope/10000;
            p.adc[8*t+c]+=noise(seed*271+n*8+c,amplitude);
        }
    }
    return p;
}
}
