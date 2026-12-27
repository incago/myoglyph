#pragma once
#include "window.hpp"
#include <cstdlib>

// G5S strokes only. The assumed cyclic channel order needs verification on a
// real band. All angles are relative channel offsets, never physical degrees.
namespace bridge::emg {
using Prompts=std::array<Features,6>; // ordered ㅎ ㅏ ㄴ ㄱ ㅡ ㄹ
enum class Gate { Pass, Uncalibrated, Weak, Diffuse, Stationary };
enum class Fit { Missing, Weak, Ambiguous, Inconsistent, Ready };

class Alignment {
    using Profile=std::array<int,8>;
    unsigned shift=0;
    Fit state=Fit::Missing;
    // Ignore the middle crossover and trailing release. Remove the common
    // floor per phase, then normalize channel masses to 256 units.
    static bool shape(const Features& x,unsigned start,Profile& out) {
        for(unsigned c=0;c<8;c++) {
            out[c]=0;
            for(unsigned t=start;t<start+3;t++) out[c]+=x[8*t+c];
        }
        auto sorted=out;
        std::sort(sorted.begin(),sorted.end());
        const int floor=sorted[1];
        if(sorted[7]-floor<60) return false;
        int sum=0;
        for(auto &v:out) { v=std::max(0,v-floor-6); sum+=v; }
        for(auto &v:out) v=(256*v+sum/2)/sum;
        return true;
    }
    static Gate inspect(const Features& x,Profile& a,Profile& b) {
        for(auto v:x) if(v<0) return Gate::Weak;
        if(!shape(x,0,a) || !shape(x,4,b)) return Gate::Weak;
        int delta=0;
        for(const auto *row:{&a,&b}) {
            int peak=0;
            for(unsigned i=0;i<8;i++) peak=std::max(peak,(*row)[i]+(*row)[(i+1)%8]);
            if(peak<160) return Gate::Diffuse;
        }
        for(unsigned i=0;i<8;i++) delta+=std::abs(a[i]-b[i]);
        return delta<140 ? Gate::Stationary:Gate::Pass;
    }
    // Squared residual for a full cyclic shift and an eighth-channel fraction.
    static int cost(const Profile &ref,const Profile &now,unsigned q) {
        int total=0;
        for(unsigned i=0;i<8;i++) {
            int expected=(ref[i]*(8-int(q%8))+ref[(i+7)%8]*int(q%8)+4)/8;
            int diff=expected-now[(i+q/8)%8];
            total+=diff*diff;
        }
        return total;
    }
public:
    Fit status() const { return state; }
    bool ready() const { return state==Fit::Ready; }
    int eighths() const { return shift>32?int(shift)-64:int(shift); }
    static Alignment nominal() { Alignment a; a.state=Fit::Ready; return a; }
    Fit fit(const Prompts& reference,const Prompts& worn) {
        // A failed refit invalidates the previous session's estimate.
        *this={};
        std::array<int,64> total{};
        std::array<unsigned,6> best{};
        for(unsigned j=0;j<reference.size();j++) {
            Profile a,b,c,d;
            if(inspect(reference[j],a,b)!=Gate::Pass || inspect(worn[j],c,d)!=Gate::Pass)
                return state=Fit::Weak;
            int minCost=1000000;
            for(unsigned q=0;q<64;q++) {
                int v=cost(a,c,q)+cost(b,d,q);
                total[q]+=v;
                if(v<minCost) { minCost=v; best[j]=q; }
            }
        }
        unsigned q=unsigned(std::min_element(total.begin(),total.end())-total.begin());
        if(total[q]>6*24000) return state=Fit::Inconsistent;
        unsigned votes=0;
        for(auto j:best) if((j+64-q+2)%64<=4) ++votes;
        if(votes<5) return state=Fit::Inconsistent;
        for(unsigned j=0;j<64;j++) {
            unsigned dist=(j+64-q)%64;
            if(dist>=6 && dist<=58 && total[j]-total[q]<6*10000)
                return state=Fit::Ambiguous;
        }
        shift=q;
        return state=Fit::Ready;
    }
    Gate apply(const Features& x,Features& out) const {
        if(!ready()) return Gate::Uncalibrated;
        Profile a,b;
        const auto gate=inspect(x,a,b);
        if(gate!=Gate::Pass) return gate;
        const int w=int(shift%8),u=8-w;
        int peak=0;
        // Undo integer channel permutation and approximately undo adjacent
        // channel mixing with six bounded nonnegative least-squares steps.
        // Avoid direct inversion at the singular half-channel position.
        std::array<int,64> restored{};
        for(unsigned t=0;t<8;t++) {
            Profile y,v{};
            for(unsigned i=0;i<8;i++) y[i]=x[8*t+(i+shift/8)%8];
            if(!w) {
                for(unsigned i=0;i<8;i++) out[8*t+i]=int8_t(y[i]);
                continue;
            }
            for(unsigned step=0;step<6;step++) {
                Profile err;
                for(unsigned i=0;i<8;i++) err[i]=8*y[i]-u*v[i]-w*v[(i+7)%8];
                for(unsigned i=0;i<8;i++)
                    v[i]=std::clamp(v[i]+(u*err[i]+w*err[(i+1)%8])/64,0,255);
            }
            for(unsigned i=0;i<8;i++) {
                restored[8*t+i]=v[i];
                peak=std::max(peak,v[i]);
            }
        }
        if(w) {
            if(!peak) return Gate::Weak;
            for(unsigned i=0;i<64;i++) out[i]=int8_t((127*restored[i]+peak/2)/peak);
        }
        return Gate::Pass;
    }
};
}
