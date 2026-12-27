#pragma once
#include "activity.hpp"

namespace bridge::emg {
// Locate a hidden join between two observed, gradual channel transitions.
// back(0) is the current packet. No raw ADC archive or prompt is needed.
struct SharedCut {
    unsigned end=0,nextPivot=0;
};
template<class History>
SharedCut estimateShared(History back,unsigned count,unsigned pivot,unsigned held,
                         unsigned next,unsigned pace) {
    if(count<36 || count>192 || pivot<7 || count<=pivot+14 || held==next) return {};
    // An abrupt change belongs to the decision tree. Require evidence of
    // simultaneous activity and a stable preceding single-channel plateau.
    bool overlap=false;
    unsigned transition=count-1;
    for(unsigned ago=0;ago<7;ago++) {
        const auto& row=back(ago);
        auto a=row[held],b=row[next];
        if(std::min(a,b)>180 && std::min(a,b)*5>std::max(a,b)) overlap=true;
        if(b>=a) transition=count-1-ago;
        else break;
    }
    if(!overlap || transition<pivot+14) return {};
    unsigned stable=0;
    for(unsigned i=pivot+2;i+2<transition;i++) {
        const auto& row=back(count-1-i);
        if(row[held]>=600 && row[held]==*std::max_element(row.begin(),row.end())) ++stable;
    }
    if(stable*5<(transition-pivot-4)*4) return {};

    // Each candidate must leave a plausible second phase and the onset of
    // another stroke. Prefer a sustained level change near the timing prior.
    const unsigned low=std::max({24u,pivot+7,pivot+pivot/3,transition>76?transition-76:0u});
    const unsigned high=std::min({112u,pivot*4,transition-7});
    if(low>high)return {};
    const unsigned center=std::clamp((pivot+transition)/2,low,high);
    const unsigned target=pace?std::clamp((center+2*pace)/3,low,high):center;
    int best=-100000;
    unsigned cut=0;
    for(unsigned i=low;i<=high;i++) {
        uint32_t left=0,right=0;
        for(unsigned j=0;j<6;j++) {
            left+=back(count-i+j)[held];
            right+=back(count-i-1-j)[held];
        }
        if(!left || !right)continue;
        const int change=int(uint64_t(std::max(left,right)-std::min(left,right))*100/(left+right));
        const int score=std::min(18,change)-std::abs(int(i)-int(target));
        if(score>best) { best=score; cut=i; }
    }
    return {cut,transition};
}
}
