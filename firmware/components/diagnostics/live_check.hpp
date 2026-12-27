#pragma once
#include "habit_check.hpp"
#include "inference_engine/live_profile.hpp"

namespace bridge::check::habit {
// The perturbation is only known to the signal generator, never the estimator.
inline Features moved(const Features& x,int eighths) {
    Features out{};
    unsigned q=unsigned(eighths+64)%64,w=q%8;
    for(unsigned t=0;t<64;t+=8)
        for(unsigned i=0;i<8;i++)
            out[t+(i+q/8)%8]=int8_t((x[t+i]*(8-w)+x[t+(i+7)%8]*w+4)/8);
    return out;
}
inline emg::Alignment refit(const Habits& h,int firstShift,int secondShift,
                            const Sample (&batch)[96]=samples) {
    emg::Prompts a{},b{};
    for(unsigned j=0;j<6;j++) {
        auto id=symbols.find(U"ㅎㅏㄴㄱㅡㄹ"[j]);
        a[j]=moved(batch[id].x,firstShift);
        b[j]=moved(batch[24+id].x,secondShift);
    }
    Classifier model(trained);
    return LiveProfile::calibrate(model,h,a,b);
}
struct Trial {
    int shift=0,total=0,fixed=0,aligned=0,live=0,harmed=0,rejected=0,scale=1000,updates=0;
};
inline Trial replay(const Habits& h,const emg::Alignment& fit,int shift,unsigned durationPercent,
                    const Sample (&batch)[96]=samples) {
    Trial r;
    if(!fit.ready()) return r;
    r.shift=fit.eighths();
    Classifier model(trained);
    LiveProfile session;
    auto choose=[&](Prediction p,const Features& x,unsigned ms) {
        int id=h.choose(p,x,ms);
        return id==p.id || model.permitsRunner(id,x)?id:p.id;
    };
    // First two sets are reserved for prompts. Score the other two only.
    for(unsigned i=48;i<96;i++) {
        const auto& s=batch[i];
        auto input=moved(s.x,shift);
        unsigned ms=(s.ms*durationPercent+50)/100;
        const int truth=int(s.id);
        ++r.total;
        Features x;
        if(emg::Alignment::nominal().apply(input,x)==emg::Gate::Pass)
            r.fixed+=choose(model.predict(x),x,ms)==truth;
        if(fit.apply(input,x)!=emg::Gate::Pass) {
            ++r.rejected;
            session.interrupt();
            continue;
        }
        const auto p=model.predict(x);
        const int aligned=choose(p,x,ms);
        const int live=choose(p,x,session.normalized(ms));
        r.aligned+=aligned==truth;
        r.live+=live==truth;
        r.harmed+=aligned==truth && live!=truth;
        r.rejected+=live<0;
        if(live==p.id && live>=0) session.observe(h,p,x,ms);
        else session.interrupt();
    }
    r.scale=int(session.permille());
    r.updates=int(session.changes());
    return r;
}
}
