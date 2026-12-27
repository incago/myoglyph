#pragma once
#include "activity.hpp"
#include "boundary.hpp"
#include "shared.hpp"

namespace bridge::emg {
// Synthetic experiments only. A sustained channel handoff separates the two
// phases. A release followed by renewed activity can separate two strokes
// even if they share the same channel. Shared mode can retain a partial stroke.
class IrregularBoundary {
    unsigned length=0,first=0,second=0,split=0,votes=0,last=0,previous=0;
    uint64_t start=0;
    BoundaryFrame prior{};
public:
    unsigned pivot=0;
    bool learnedEdge=false;
    unsigned retained=1;
    bool restart=false;
    unsigned packets() const { return length; }
    bool pending() const { return length!=0; }
    template<class History>
    Event push(const Packet& p,const std::array<uint32_t,8>& row,Segment& segment,
               const BoundaryTree* model,bool shared,unsigned pace,History back) {
        const auto frame=BoundaryFrame::measure(p,row);
        const unsigned ch=frame.channel,span=frame.span;
        const auto peak=row[ch];
        const bool rest=span<=26;
        if(!length && rest) return Event::None;
        // Energy can also dip during the crossfade. Wait for a stable
        // second phase before interpreting a rebound as a new stroke.
        const bool rebound=split && length-split>=7 && last<175 && previous<285 &&
                           span>210 && (ch!=second || span*10>last*19);
        // Retain the established release path. Only let the learned model
        // add edges after a stable second phase, outside the handoff.
        const bool eligible=split && length>=24 && length-split>=7;
        // With neither release nor channel change a gain fluctuation alone
        // is not enough evidence for a new letter.
        const bool learned=model && eligible && !rest && last>=175 && ch!=second &&
                           model->score(frame.compare(prior))>=model->threshold;
        // A gradual two-channel crossover can momentarily resemble a
        // release or a tree edge. Let it settle before choosing the split.
        bool crossing=false;
        if(shared && eligible && !rest) {
            for(unsigned ago=0;ago<4;ago++) {
                const auto& sample=back(ago);
                for(unsigned c=0;c<8;c++)
                    if(c!=second && sample[c]>180 && sample[second]>180 &&
                       std::min(sample[c],sample[second])*5>std::max(sample[c],sample[second]))
                        crossing=true;
            }
        }
        const bool edge=(rebound || learned) && !crossing;
        if(length && (rest || edge)) {
            if(length>112) return Event::Long;
            if(!eligible || (!model && (last>=175 || previous>=285)))
                return Event::Incomplete;
            segment={start,p.us,0,uint8_t((1u<<first)|(1u<<second))};
            const auto mid=split;
            *this={};
            pivot=mid;
            learnedEdge=learned;
            if(!rest) { length=1; first=ch; start=p.us; last=span; prior=frame; }
            return Event::Complete;
        }
        if(!length) { first=ch; start=p.us; }
        if(++length>(shared && split?192u:112u)) return Event::Long;
        prior=frame;
        previous=last;
        last=span;
        if(!split) {
            if(ch!=first && peak>row[first]*5/4) {
                if(ch!=second) { second=ch; votes=0; }
                if(++votes>=2) {
                    split=length-2;
                    if(split<7) return Event::Short;
                }
            } else votes=0;
        } else if(ch!=second && peak>row[second]*2) {
            if(!shared || restart) return Event::Incomplete;
            const auto cut=estimateShared(back,length,split,second,ch,pace);
            if(!cut.end)return Event::Incomplete;
            // Keep the second letter in the ring. Its onset was observed
            // before we could emit the first letter, so re-arm next packet.
            retained=length-cut.end;
            const auto end=start+uint64_t(cut.end)*1000000/128;
            segment={start,end,0,uint8_t((1u<<first)|(1u<<second))};
            pivot=split;
            split=cut.nextPivot-cut.end;
            first=second;
            second=ch;
            start=end;
            length=retained;
            restart=true;
            learnedEdge=false;
            return Event::Complete;
        }
        if(restart) { restart=false;return Event::Start; }
        return length==Activity::attack?Event::Start:Event::None;
    }
};
}
