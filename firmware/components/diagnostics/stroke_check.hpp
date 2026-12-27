#pragma once
#include "stroke_fixture.hpp"
#include "emg_processor/stroke.hpp"
#include "emg_processor/alignment.hpp"
#include "hangul_input/composer.hpp"
#include "inference_engine/habits.hpp"

namespace bridge::check {
#include "stroke_weights.hpp"
#include "boundary_weights.hpp"
static_assert(trained.synthetic && stroke_features);

// Runs before radio startup with a separate, local draft and no output sink.
inline bool continuous(const Habits* profile=nullptr) {
    static emg::Strokes detector; // keep the packet history off the task stack
    Classifier model(trained);
    static emg::Prompts reference,current;
    emg::Alignment position;
    // First collect two isolated synthetic prompts, then test a fresh replay.
    for(unsigned pass=0;pass<4;pass++) {
        const bool joined=pass==3;
        if(joined) position=emg::Alignment::nominal();
        if(!detector.begin(fixture::format,60,true,
                           joined?emg::Cadence::Learned:emg::Cadence::Standard,&boundaryTree)) return false;
        hangul::Draft draft;
        unsigned accepted=0;
        uint64_t seq=0;
        auto push=[&](Packet p) {
            if(pass && !joined) {
                const auto original=p.adc;
                for(unsigned i=0;i<128;i++) p.adc[i]=(unsigned(original[i])+original[i/8*8+(i+7)%8])/2;
            }
            Features x{};
            auto r=detector.push(p,x);
            switch(r.event) {
                case emg::Event::Complete: {
                    if(accepted>=6) return false;
                    if(pass<2) {
                        (pass==0?reference:current)[accepted++]=x;
                        return true;
                    }
                    Features corrected;
                    if(position.apply(x,corrected)!=emg::Gate::Pass) return false;
                    auto result=model.predict(corrected);
                    if(profile) {
                        unsigned ms=unsigned((r.segment.endUs-r.segment.startUs+500)/1000);
                        int next=profile->choose(result,corrected,ms);
                        if(next!=result.id && model.permitsRunner(next,corrected)) result.id=next;
                    }
                    ++accepted;
                    return result.id>=0 && draft.input(symbols[result.id]);
                }
                case emg::Event::None:
                case emg::Event::Ready:
                case emg::Event::Start: return true;
                default: return false;
            }
        };
        for(;seq<80;seq++) if(!push(fixture::quiet(seq))) return false;
        unsigned seed=113+pass*31;
        for(auto jamo:std::u32string_view(U"ㅎㅏㄴㄱㅡㄹ")) {
            const unsigned duration=36+seed%36;
            for(unsigned i=0;i<duration;i++,seq++)
                if(!push(fixture::stroke(seq,symbols.find(jamo),i,duration,seed))) return false;
            if(!joined) for(unsigned i=0;i<40;i++,seq++) if(!push(fixture::quiet(seq))) return false;
            ++seed;
        }
        if(joined && !push(fixture::quiet(seq))) return false;
        if(detector.finish()!=emg::Event::None || accepted!=6) return false;
        if(pass==1 && (position.fit(reference,current)!=emg::Fit::Ready || position.eighths()!=4)) return false;
        if(pass>=2 && draft.preview().view()!=U"한글") return false;
    }
    Features still{},ignored{};
    for(unsigned t=0;t<8;t++) still[t*8]=127;
    return position.apply(still,ignored)==emg::Gate::Stationary;
}
}
