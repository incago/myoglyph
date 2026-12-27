#pragma once
#include "emg_processor/window.hpp"
#include <climits>
#include "text_input/language.hpp"

namespace bridge {
// Keep the original aggregate prefix so existing CNN headers still work.
struct Weights {
    static constexpr int filters=12;
    uint8_t labels;
    uint8_t ids[24];
    int8_t conv[12*8*3];
    int8_t dense[24*96];
    bool synthetic;
    uint8_t minGap=0;
};
struct TemporalWeights {
    static constexpr int filters=8;
    uint8_t labels;
    uint8_t ids[24];
    int8_t conv[8*8*3];
    int8_t dense[24*64];
    bool synthetic;
    uint8_t minGap;
    int8_t depth[8*3];
};
struct Prediction { int id=-1; int margin=0; int gap=0; int runner=-1; bool inactive=false; };
struct Engine {
    virtual input::Language language() const { return input::Language::Korean; }
    virtual Prediction predict(const Features&) const=0;
    virtual bool permitsRunner(int,const Features&) const { return true; }
    // Keep calibration probes pure. Only completed, gated strokes count.
    virtual bool startStrokes(bool) const { return true; }
    virtual bool recognize(const Features& x,Prediction& result) const {
        result=predict(x);
        return true;
    }
    virtual ~Engine()=default;
};

template<class W>
class Classifier final: public Engine {
    const W &w;
    static constexpr int channels=W::filters, width=channels*8;
    static constexpr bool temporal=channels==8;
    using Hidden=std::array<int32_t,width>;
    static bool normalize(Hidden &h) {
        int peak=*std::max_element(h.begin(),h.end());
        if(!peak) return false;
        // One division per layer. The reciprocal rounds down, so for n < 2^32
        // the high product underestimates floor(n/peak) by at most one.
        const uint32_t scale=UINT32_MAX/uint32_t(peak);
        for(auto &v:h) {
            const uint32_t n=127*v+peak/2;
            const uint32_t q=uint32_t((uint64_t(n)*scale)>>32);
            v=q+(n-q*peak>=uint32_t(peak));
        }
        return true;
    }
public:
    static constexpr unsigned scratchBytes=sizeof(Hidden);
    explicit Classifier(const W &weights): w(weights) {}
    Prediction predict(const Features& x) const override {
        if (w.labels<2 || w.labels>24 || w.minGap>100) return {};
        Hidden h;
        for(int f=0;f<channels;f++) for(int t=0;t<8;t++) {
            int32_t sum=0;
            // CNN uses centered padding. TCN reads only the present and past.
            const int start=t-(temporal?2:1);
            for(int k=std::max(0,-start);k<std::min(3,8-start);k++) {
                for(int c=0;c<8;c++)
                    sum+=int(x[(start+k)*8+c])*w.conv[(f*8+c)*3+k];
            }
            h[f*8+t]=std::max<int32_t>(0,sum);
        }
        if(!normalize(h)) return {-1,0,0,-1,true};
        if constexpr(temporal) {
            // Reverse order preserves earlier activations for dilation 2 in place.
            for(int f=0;f<channels;f++) {
                auto *a=h.data()+8*f;
                const auto *d=w.depth+3*f;
                for(int t=7;t>=4;t--) a[t]=std::max<int32_t>(0,a[t]*d[2]+a[t-2]*d[1]+a[t-4]*d[0]);
                for(int t=3;t>=2;t--) a[t]=std::max<int32_t>(0,a[t]*d[2]+a[t-2]*d[1]);
                for(int t=1;t>=0;t--) a[t]=std::max<int32_t>(0,a[t]*d[2]);
            }
            if(!normalize(h)) return {-1,0,0,-1,true};
        }
        int top=INT_MIN, second=INT_MIN, best=-1, runner=-1;
        for(int k=0;k<w.labels;k++) {
            if(w.ids[k]>=24) return {};
            int score=0;
            for(int i=0;i<width;i++) score+=h[i]*w.dense[width*k+i];
            if(score>top) { second=top; runner=best; top=score; best=w.ids[k]; }
            else if(score>second) { second=score; runner=w.ids[k]; }
        }
        if(top==second) return {};
        // Relative separation of the two highest scores, not a probability.
        const int gap=std::min(100,(top-second)*100/std::max(top,-second));
        return {gap<w.minGap ? -1 : best,top-second,gap,gap<w.minGap ? -1 : runner};
    }
};
// Optional open-set check. Use the same normalized 64 features as training.
// A plain model stores neither the table nor an additional scratch buffer.
template<unsigned N>
struct Prototypes {
    uint16_t radius;
    uint8_t centers[N*64];

    template<class W>
    Prediction filter(Prediction result,const W& w,const Features& x) const {
        if(result.id<0) return result;
        for(unsigned k=0;k<w.labels && k<N;k++) if(w.ids[k]==result.id) {
            unsigned distance=0;
            for(unsigned i=0;i<64;i++) {
                const int delta=int(x[i])-centers[k*64+i];
                distance+=delta<0?-delta:delta;
            }
            if(distance>radius) result.id=result.runner=-1;
            return result;
        }
        return {};
    }
};
template<class W,unsigned N>
struct Calibrated { W network; Prototypes<N> prototypes; };

template<class W,unsigned N>
class Classifier<Calibrated<W,N>> final: public Engine {
    const Calibrated<W,N>& w;
public:
    static constexpr unsigned scratchBytes=Classifier<W>::scratchBytes;
    explicit Classifier(const Calibrated<W,N>& weights):w(weights) {}
    bool permitsRunner(int id,const Features& x) const override {
        return w.prototypes.filter(Prediction{id},w.network,x).id>=0;
    }
    Prediction predict(const Features& x) const override {
        if(w.network.labels!=N) return {};
        return w.prototypes.filter(Classifier<W>(w.network).predict(x),w.network,x);
    }
};
using Cnn=Classifier<Weights>;
}
