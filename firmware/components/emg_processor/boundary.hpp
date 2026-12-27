#pragma once
#include "window.hpp"

namespace bridge::emg {
// Shared training / inference transform. All quantities are local to two
// packets. No prompt, seed, stroke duration, label or phase index is input.
using BoundaryFeatures=std::array<uint8_t,8>;
struct BoundaryFrame {
    std::array<uint32_t,8> energy{};
    unsigned channel=0,span=0;
    static BoundaryFrame measure(const Packet& p,const std::array<uint32_t,8>& row) {
        const unsigned ch=unsigned(std::max_element(row.begin(),row.end())-row.begin());
        unsigned lo=65535,hi=0;
        for(unsigned i=ch;i<128;i+=8) {
            lo=std::min(lo,unsigned(p.adc[i]));
            hi=std::max(hi,unsigned(p.adc[i]));
        }
        return {row,ch,hi-lo};
    }
    BoundaryFeatures compare(const BoundaryFrame& prev) const {
        auto byte=[](unsigned v){ return uint8_t(std::min(255u,v)); };
        unsigned peak=energy[channel],old=prev.energy[prev.channel];
        return {byte(span/2),byte(prev.span/2),byte(peak/16),byte(old/16),
                byte(255*energy[prev.channel]/std::max(1u,peak)),
                byte(255*prev.energy[channel]/std::max(1u,old)),
                byte(64*span/std::max(1u,prev.span)),byte(64*peak/std::max(1u,old))};
    }
};
struct BoundaryNode {
    uint8_t field,cut,left,right; // field 255 denotes a leaf, cut its score
};
struct BoundaryTree {
    const BoundaryNode *nodes;
    unsigned count,threshold;
    uint8_t score(const BoundaryFeatures& x) const {
        unsigned i=0;
        for(unsigned depth=0;nodes && i<count && depth<=7;depth++) {
            const auto& node=nodes[i];
            if(node.field==255) return node.cut;
            if(node.field>=x.size()) break;
            i=x[node.field]<=node.cut?node.left:node.right;
        }
        return 0;
    }
};
}
