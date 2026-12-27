#pragma once
#include "activity.hpp"

namespace bridge::emg {
// Experimental two-phase decoder for synthetic ADC. A change in the
// dominant channel marks the middle, not the end, of the current stroke.
// Half-packet resolution preserves odd packet lengths. No target clock,
// text, label count or generator settings enter this state machine.
class JoinedBoundary {
    unsigned halves=0,first=0,second=0,mid=0;
    uint64_t startUs=0;
    bool weak=false;
    static constexpr unsigned minHalf=28,maxHalf=96;
    static unsigned dominant(const Packet& p,unsigned offset) {
        unsigned peak=0,next=0,id=8;
        for(unsigned c=0;c<8;c++) {
            unsigned sum=0;
            for(unsigned i=offset+c+8;i<offset+64;i+=8)
                sum+=std::abs(int(p.adc[i])-int(p.adc[i-8]));
            if(sum>peak) { next=peak; peak=sum; id=c; }
            else next=std::max(next,sum);
        }
        // Synthetic rest spans at most 12 ADC counts per difference.
        if(peak<=7*12) return 8;
        return peak>=2*next ? id:9;
    }
public:
    bool pending() const { return halves!=0; }
    Event push(const Packet& p,Segment& segment) {
        for(unsigned offset:{0u,64u}) {
            const unsigned ch=dominant(p,offset);
            if(ch==8 && !halves && !offset && dominant(p,64)==8) return Event::None;
            // Bridge one weak interior half-packet only when both neighbours
            // agree. Never guess at an onset, channel change or predicted end.
            if(ch==8 && halves && !weak && (mid ? halves+1<2*mid : halves<maxHalf)) {
                weak=true;
                ++halves;
                continue;
            }
            if(ch>=8 || (weak && ch!=(mid?second:first))) return Event::Incomplete;
            weak=false;
            if(!halves) { first=ch; startUs=p.us; }
            if(!mid && ch!=first) {
                if(halves<minHalf) return Event::Short;
                mid=halves;
                second=ch;
            }
            if(mid && ch!=second) return Event::Incomplete;
            if(++halves>maxHalf && !mid) return Event::Long;
        }
        if(mid && halves==2*mid) {
            segment.startUs=startUs;
            segment.endUs=p.us+7812+(p.seq&1);
            segment.channels=uint8_t((1u<<first)|(1u<<second));
            halves=mid=0;
            return Event::Complete;
        }
        return halves==2*Activity::attack ? Event::Start:Event::None;
    }
};
}
