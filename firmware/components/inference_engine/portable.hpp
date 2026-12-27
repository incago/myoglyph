#pragma once
#include "inference_engine/cnn.hpp"

namespace bridge {
// Bounded loader for fixed windows or variable-length strokes. Never compile an imported file as source.
class Portable {
    Weights cnn{};
    TemporalWeights tcn{};
    Prototypes<24> guard{};
    bool ready=false, temporal=false, calibrated=false;
    template<class W>
    bool read(W& w,const uint8_t* bytes,unsigned size) {
        const unsigned n=bytes[7], width=W::filters*8;
        if(n<2 || n>24 || bytes[5]>1 || bytes[6]>100 ||
           size!=8+n+sizeof(w.conv)+n*width+(temporal?24:0)+(calibrated?2+n*64:0)) return false;
        w.labels=n;
        w.synthetic=bytes[5]!=0;
        w.minGap=bytes[6];
        unsigned pos=8;
        for(unsigned i=0;i<n;i++) {
            const auto id=bytes[pos++];
            if(id>=24 || (i && id<=w.ids[i-1])) return false;
            w.ids[i]=id;
        }
        const auto end=pos+sizeof(w.conv)+n*width+(temporal?24:0);
        for(unsigned i=pos;i<end;i++) if(bytes[i]==128) return false;
        for(auto &v:w.conv) v=int8_t(bytes[pos++]);
        for(unsigned i=0;i<n*width;i++) w.dense[i]=int8_t(bytes[pos++]);
        if constexpr(W::filters==8) for(auto &v:w.depth) v=int8_t(bytes[pos++]);
        if(calibrated) {
            guard.radius=bytes[pos]|(unsigned(bytes[pos+1])<<8);
            pos+=2;
            if(guard.radius>64*127) return false;
            for(unsigned i=0;i<n*64;i++) {
                if(bytes[pos]>127) return false;
                guard.centers[i]=bytes[pos++];
            }
        }
        return pos==size;
    }
public:
    static constexpr unsigned limit=8+24+12*8*3+24*96+2+24*64;
    bool load(const uint8_t* bytes,unsigned size,bool strokes=false) {
        ready=false;
        if(!bytes || size<8 || size>limit || bytes[0]!='G' || bytes[1]!='5' || bytes[2]!=(strokes?'S':'M') ||
           (bytes[3]!='1' && bytes[3]!='2') || bytes[4]>1) return false;
        calibrated=bytes[3]=='2';
        temporal=bytes[4]!=0;
        ready=temporal?read(tcn,bytes,size):read(cnn,bytes,size);
        return ready;
    }
    bool accepts(bool synthetic) const {
        return ready && synthetic==(temporal?tcn.synthetic:cnn.synthetic);
    }
    bool permitsRunner(int id,const Features& x) const {
        if(!calibrated) return true;
        Prediction candidate{id};
        return (temporal?guard.filter(candidate,tcn,x):guard.filter(candidate,cnn,x)).id>=0;
    }
    Prediction predict(const Features& x,bool synthetic) const {
        if(!accepts(synthetic)) return {};
        auto result=temporal?Classifier(tcn).predict(x):Classifier(cnn).predict(x);
        if(!calibrated) return result;
        return temporal?guard.filter(result,tcn,x):guard.filter(result,cnn,x);
    }
};
}
