#pragma once
#include "habits.hpp"
#include "hangul_input/dubeol.hpp"
#include "emg_processor/alignment.hpp"

namespace bridge {
// Session-local estimates only. No feature or label is written back to G5P.
class LiveProfile {
    std::array<unsigned,5> ratios{};
    unsigned used=0,scale=1000,updates=0;
public:
    unsigned permille() const { return scale; }
    unsigned changes() const { return updates; }
    unsigned normalized(unsigned ms) const {
        return ms<50 || ms>1500 ? ms : (ms*1000+scale/2)/scale;
    }
    unsigned typical(unsigned base) const { return (base*scale+500)/1000; }
    void interrupt() { used=0; }
    // Called only after draft acceptance, with the unmodified classifier output.
    bool observe(const Habits& h,Prediction p,const Features& x,unsigned ms) {
        if(p.id<0 || p.id>=24 || p.gap<30 || ms<50 || ms>1500) {
            interrupt(); return false;
        }
        const auto& ref=h.patterns[p.id];
        if(ref.ms<50 || ref.ms>1500 || ref.distance(x,ref.ms)>1100) {
            interrupt(); return false;
        }
        const unsigned ratio=(ms*1000+ref.ms/2)/ref.ms;
        if(ratio<500 || ratio>2000) { interrupt();return false; }
        ratios[used++]=ratio;
        if(used<ratios.size()) return false;
        used=0;
        std::sort(ratios.begin(),ratios.end());
        if(ratios[3]-ratios[1]>300) return false;
        const auto target=std::clamp(ratios[2],650u,1600u);
        if(target+50>=scale && target<=scale+50) return false;
        scale=std::clamp(target,scale-150,scale+150);
        ++updates;
        return true;
    }

    // Two independent, explicitly prompted ㅎ ㅏ ㄴ ㄱ ㅡ ㄹ captures.
    // Never infer channel rotation from the classifier's own labels.
    static emg::Alignment calibrate(const Engine& model,const Habits& h,const emg::Prompts& first,
                                    const emg::Prompts& second) {
        constexpr std::u32string_view prompt=U"ㅎㅏㄴㄱㅡㄹ";
        emg::Prompts reference{};
        for(unsigned i=0;i<6;i++) {
            auto& p=h.patterns[symbols.find(prompt[i])];
            if(!p.ms || first[i]==second[i]) return {};
            reference[i]=p.center;
        }
        emg::Alignment a,b;
        if(a.fit(reference,first)!=emg::Fit::Ready ||
           b.fit(reference,second)!=emg::Fit::Ready) return {};
        const int d=std::abs(a.eighths()-b.eighths());
        if(std::min(d,64-d)>2) return {};
        unsigned before=0,after=0;
        int oldHits=0,newHits=0,oldGap=0,newGap=0;
        for(unsigned i=0;i<6;i++) {
            Features restored;
            if(a.apply(second[i],restored)!=emg::Gate::Pass) return {};
            const auto& ref=h.patterns[symbols.find(prompt[i])];
            // Require support from the independent prompt in classifier space
            // too. Similarity alone can favour a noisy fractional inverse.
            const int id=int(symbols.find(prompt[i]));
            const auto old=model.predict(second[i]),candidate=model.predict(restored);
            if(old.id==id) { ++oldHits; oldGap+=old.gap; }
            if(candidate.id==id) { ++newHits; newGap+=candidate.gap; }
            before+=ref.distance(second[i],ref.ms);
            after+=ref.distance(restored,ref.ms);
        }
        if(after>6*1100) return {};
        if(std::abs(a.eighths())<=1 && before<=after+6*64)
            return emg::Alignment::nominal();
        if(oldHits>=3 && (std::abs(a.eighths())<=4 || newHits<=oldHits || newGap<=oldGap))
            return emg::Alignment::nominal();
        if(after>=before || newHits<3) return {};
        return a;
    }
};
}
