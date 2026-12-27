#pragma once
#include "diagnostics/emg_fixture.hpp"
#include "emg_processor/stroke.hpp"
#include "emg_processor/alignment.hpp"
#include "inference_engine/cnn.hpp"

// Offline stress fixtures only. The channel ring and coefficients are invented
// test parameters, not a sensor layout, a physiological fit or recorded data.
namespace bridge::wear {
constexpr unsigned limit=24, warmup=80, rest=56, bins=256;
struct Settings {
    unsigned rotation=0, spill=0, fatigue=0, contact=0, noise=0, motion=0;
    unsigned hum=60, notch=60, duration=55, channel=0;
    uint32_t seed=750;
    bool valid() const {
        return std::max({rotation,spill,fatigue,contact,noise,motion})<=100 &&
               (hum==0 || hum==50 || hum==60) && (notch==0 || notch==50 || notch==60) &&
               duration>=28 && duration<=96 && channel<8;
    }
};

struct Schedule {
    unsigned count=0;
    uint8_t ids[limit]{};
    unsigned packets(const Settings &s) const { return warmup+count*(s.duration+rest); }
    unsigned start(unsigned i,const Settings &s) const { return warmup+i*(s.duration+rest); }
    bool valid() const {
        if(count==0 || count>limit) return false;
        for(unsigned i=0;i<count;i++) if(ids[i]>=24) return false;
        return true;
    }
};

// Counter-based independent noise streams keep the underlying movement identical
// when one parameter changes. All mixing uses original channel samples.
class Generator {
    Settings s;
    Schedule plan;
    int history[8]{},gain[8]{};
    static int wave(unsigned sample,unsigned hz,int peak) {
        if(!hz || !peak) return 0;
        const unsigned phase=sample*hz%2048;
        return int(std::round(peak*std::sin(6.283185307179586*phase/2048.0)));
    }
public:
    Generator(const Settings &options,const Schedule &sequence):s(options),plan(sequence) {
        for(unsigned c=0;c<8;c++) gain[c]=100+fixture::noise(s.seed*7993u+c,12);
    }
    // Called in sequence, including calibration and rests. No per-packet resets.
    Packet next(unsigned seq) {
        Packet p{seq,fixture::timeUs(seq),{}};
        const unsigned stride=s.duration+rest;
        const unsigned elapsed=seq<warmup?0:seq-warmup;
        const unsigned index=elapsed/stride,pos=elapsed%stride;
        const bool active=seq>=warmup && pos<s.duration && index<plan.count;
        const unsigned id=active?plan.ids[index]:0;
        const unsigned first=id%8,second=(first+1+id/8)%8;
        const int fatigue=int(s.fatigue*elapsed/(plan.packets(s)-warmup));
        const int smooth=28+fatigue/2;
        for(unsigned t=0;t<16;t++) {
            const unsigned n=seq*16+t;
            const uint32_t key=s.seed*2654435761u+n*8;
            const int phase=int((pos*16+t)*1000/(s.duration*16));
            const int envelope=active?std::min({100,phase,1000-phase}):0;
            const int blend=std::clamp((phase-400)/2,0,100);
            const int hum=wave(n,s.hum,int(s.noise)*2);
            const int drift=wave(n,3,int(s.contact)*2);
            const bool extra=seq>=warmup && pos>=s.duration+20 && pos<s.duration+36;
            int source[8];
            for(unsigned c=0;c<8;c++) {
                const int weight=c==first?100-blend:c==second?blend:0;
                int burst=fixture::noise(key+c,300)*weight/100;
                burst=burst*envelope/100;
                burst=burst*(100-3*fatigue/4)/100;
                history[c]=(burst*(100-smooth)+history[c]*smooth)/100;
                source[c]=history[c]*gain[c]/100;
                // A distractor in the rest window is never a target jamo.
                if(extra && ((c+index)%4==0 || (c+index)%4==1))
                    source[c]+=fixture::noise(key+0x528b1341u+c,int(s.motion)*2);
            }
            for(unsigned c=0;c<8;c++) {
                auto rotate=[&](unsigned ch) {
                    return (source[ch]*(100-int(s.rotation))+source[(ch+7)%8]*int(s.rotation))/100;
                };
                const int spread=int(s.spill)*3/5;
                int v=(rotate(c)*(100-spread)+(rotate((c+1)%8)+rotate((c+7)%8))*spread/2)/100;
                if(c==s.channel) {
                    // Partial contact loss with slow baseline motion on one electrode.
                    v=v*(100-int(s.contact))/100+drift;
                    if(seq>=warmup && pos>=s.duration/3 && pos<s.duration/3+9)
                        v+=fixture::noise(key+0x6b11df89u+c,int(s.contact));
                }
                v+=hum+fixture::noise(key+0x3250efc5u+c,6)+fixture::noise(key+0x211b31adu+c,int(s.noise)/2);
                p.adc[t*8+c]=uint16_t(std::clamp(32768+v,0,65535));
            }
        }
        return p;
    }
};

struct Stroke {
    int prediction=-2; // -2 missed, -1 rejected, 0..23 classified
    int gap=0;
    uint64_t start=0,end=0;
    Features features{};
};
struct Result {
    Stroke rows[limit]{};
    unsigned correct=0,wrong=0,rejected=0,missed=0,extra=0,acceptedExtra=0,faults=0;
    uint32_t fingerprint=2166136261u;
    bool aligned() const { return !extra && !missed && !faults; }
};

inline int match(const Schedule &plan,const Settings &s,const emg::Segment &seg) {
    // Require >=50% interval IoU. Never align by event count: a false alarm
    // and a missed movement can cancel out and shift every following label.
    for(unsigned i=0;i<plan.count;i++) {
        unsigned start=plan.start(i,s);
        auto a=fixture::timeUs(start),b=fixture::timeUs(start+s.duration);
        auto lo=std::max(a,seg.startUs),hi=std::min(b,seg.endUs);
        if(hi>lo && (hi-lo)*2>=std::max(b,seg.endUs)-std::min(a,seg.startUs)) return int(i);
    }
    return -1;
}

// Separate, guided recordings. The estimator sees only six ordered feature
// arrays, never sensor settings, evaluation labels or movement boundaries.
inline bool prompts(Settings s,emg::Prompts& out) {
    const Schedule plan{6,{13,14,1,0,22,3}}; // ㅎㅏㄴㄱㅡㄹ
    s.motion=0; // no intentional distractor during the guided exercise
    s.duration=55;
    Generator gen(s,plan);
    emg::Strokes detector;
    if(!detector.begin(fixture::format,s.notch,true)) return false;
    unsigned count=0;
    for(unsigned i=0;i<plan.packets(s);i++) {
        Features x;
        auto event=detector.push(gen.next(i),x).event;
        if(event==emg::Event::Complete) {
            if(count==out.size()) return false;
            out[count++]=x;
        } else if(event!=emg::Event::None && event!=emg::Event::Start && event!=emg::Event::Ready)
            return false;
    }
    return count==out.size() && detector.finish()==emg::Event::None;
}

struct Protection {
    emg::Alignment alignment;
    unsigned correct=0,wrong=0,rejected=0,blocked=0,acceptedExtra=0,blockedExtra=0,extra=0,missed=0,faults=0;
    std::array<int,limit> decisions{};
    std::array<emg::Gate,limit> gates{};
    void prepare(Settings s) {
        *this={};
        decisions.fill(-2);
        emg::Prompts initial,current;
        Settings base;
        base.seed=s.seed^0xc9725be1u;
        s.seed^=0x803155f3u;
        if(prompts(base,initial) && prompts(s,current)) alignment.fit(initial,current);
    }
    template<class Predict>
    void score(const Features& x,int target,int index,Predict predict) {
        Features aligned;
        auto gate=alignment.apply(x,aligned);
        int id=gate==emg::Gate::Pass?predict(aligned).id:-1;
        if(index<0) {
            ++extra;
            if(gate!=emg::Gate::Pass) ++blockedExtra;
            if(id>=0) ++acceptedExtra;
            return;
        }
        decisions[index]=id;
        gates[index]=gate;
        if(gate!=emg::Gate::Pass) ++blocked;
        if(id<0) ++rejected;
        else if(id==target) ++correct;
        else ++wrong;
    }
};

// A complete independent detector session. Only the extracted features reach
// predict(). No controller, BLE transport, real sessions or keyboard output.
template<class Predict,class Observe>
bool evaluate(const Schedule& plan,const Settings& s,Result& out,Predict predict,Observe observe,Protection* guard=nullptr) {
    out={};
    if(!plan.valid() || !s.valid()) return false;
    emg::Strokes protectedDetector;
    if(guard) {
        guard->prepare(s);
        if(!protectedDetector.begin(fixture::format,s.notch,true)) return false;
    }
    Generator source(s,plan);
    emg::Strokes detector;
    if(!detector.begin(fixture::format,s.notch)) return false;
    for(unsigned seq=0;seq<plan.packets(s);seq++) {
        auto p=source.next(seq);
        for(auto v:p.adc) out.fingerprint=(out.fingerprint^v)*16777619u;
        Features features{};
        if(guard) {
            auto r=protectedDetector.push(p,features);
            if(r.event==emg::Event::Complete) {
                int j=match(plan,s,r.segment);
                if(j>=0 && guard->decisions[j]!=-2) j=-1;
                guard->score(features,j<0?-1:plan.ids[j],j,predict);
            } else if(r.event!=emg::Event::None && r.event!=emg::Event::Start &&
                      r.event!=emg::Event::Ready) ++guard->faults;
        }
        auto reading=detector.push(p,features);
        observe(p,reading);
        if(reading.event==emg::Event::Complete) {
            const auto guess=predict(features);
            const int j=match(plan,s,reading.segment);
            if(j<0 || out.rows[j].prediction!=-2) {
                ++out.extra;
                if(guess.id>=0) ++out.acceptedExtra;
                continue;
            }
            out.rows[j]={guess.id,guess.gap,reading.segment.startUs,reading.segment.endUs,features};
            if(guess.id<0) ++out.rejected;
            else if(guess.id==plan.ids[j]) ++out.correct;
            else ++out.wrong;
        } else if(reading.event!=emg::Event::None && reading.event!=emg::Event::Start &&
                  reading.event!=emg::Event::Ready) ++out.faults;
    }
    if(detector.finish()!=emg::Event::None) ++out.faults;
    if(guard) {
        if(protectedDetector.finish()!=emg::Event::None) ++guard->faults;
        guard->missed=plan.count-guard->correct-guard->wrong-guard->rejected;
    }
    out.missed=plan.count-out.correct-out.wrong-out.rejected;
    return true;
}
}
