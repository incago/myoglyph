#pragma once
#include "cnn.hpp"
#include <cstdlib>
namespace bridge {
// Each row is one writer's average 8-phase, 8-channel pattern. Features
// are peak-normalized, so they describe relative, not absolute, strength.
struct Habits {
    struct Pattern {
        Features center{};
        uint16_t ms=0;
        unsigned distance(const Features& x,unsigned duration) const {
            unsigned sum=0;
            for(unsigned i=0;i<x.size();i++) sum+=std::abs(int(x[i])-int(center[i]));
            // Up to two average feature units per 20% change in speed.
            const unsigned delta=duration>ms?duration-ms:ms-duration;
            return sum+std::min(384u,640u*delta/ms);
        }
    };
    std::array<Pattern,24> patterns{};
    unsigned typicalMs() const {
        unsigned sum=0,count=0;
        for(auto& p:patterns) if(p.ms>=50 && p.ms<=1500) { sum+=p.ms; ++count; }
        return count>=2?sum/count:0;
    }
    int choose(Prediction p,const Features& x,unsigned ms) const {
        // A personal profile may only change an accepted top choice to its runner-up.
        if(p.id<0 || p.id>=24 || p.runner<0 || p.runner>=24 || p.gap>=50 ||
           ms<50 || ms>1500) return p.id;
        const auto &a=patterns[p.id], &b=patterns[p.runner];
        if(a.ms<50 || a.ms>1500 || b.ms<50 || b.ms>1500 || ms*2<b.ms || ms>2u*b.ms) return p.id;
        auto near=b.distance(x,ms),far=a.distance(x,ms);
        return near<=960 && near*4+256<far*3 ? p.runner:p.id;
    }
};
static_assert(sizeof(Habits)<=1600);
}
