#include "wear.hpp"
#include "continuous.hpp"
#include "diagnostics/stroke_check.hpp"
#include <cassert>
#include <iostream>
using namespace bridge;
using namespace bridge::wear;

static void positionTests() {
    emg::Prompts base,current;
    assert(prompts({},base));
    emg::Alignment alignment;
    Features result;
    assert(alignment.apply(base[0],result)==emg::Gate::Uncalibrated);
    // Verify both directions, including the cyclic boundary.
    for(int shift=-3;shift<=4;shift++) {
        for(unsigned j=0;j<6;j++) for(unsigned t=0;t<8;t++) for(int i=0;i<8;i++)
            current[j][t*8+(i+shift+8)%8]=base[j][t*8+i];
        assert(alignment.fit(base,current)==emg::Fit::Ready && alignment.eighths()==shift*8);
        for(unsigned j=0;j<6;j++) {
            assert(alignment.apply(current[j],result)==emg::Gate::Pass);
            assert(result==base[j]);
        }
    }
    Features stationary{},broad{};
    for(unsigned t=0;t<8;t++) {
        stationary[8*t+7]=int8_t(60+8*t);
        for(unsigned k=0;k<8;k+=2) broad[8*t+k]=115;
    }
    assert(alignment.apply(stationary,result)==emg::Gate::Stationary);
    assert(alignment.apply(broad,result)==emg::Gate::Diffuse);
    assert(alignment.apply({},result)==emg::Gate::Weak);
    current[0]=base[0];current[1]=base[1];current[2]=base[2];
    assert(alignment.fit(base,current)!=emg::Fit::Ready && !alignment.ready());
    assert(alignment.apply(base[0],result)==emg::Gate::Uncalibrated);
    assert(alignment.fit(base,{})==emg::Fit::Weak);
}

// Check actual DataX framing, classifier gating, draft and absence of output.
// This seed and prompt waveform are independent of the evaluated phrase.
static void streamTest() {
    demo::Continuous sim;
    assert(!sim.begin({}) && !sim.ctl.armed());
    Settings s;
    s.seed=2141;s.rotation=50;s.motion=50;
    Protection guard;
    guard.prepare(s);
    assert(guard.alignment.ready() && guard.alignment.eighths()==4);
    assert(sim.begin(guard.alignment));
    Schedule plan{6,{13,14,1,0,22,3}};
    Generator generator(s,plan);
    unsigned blocked=0;
    for(unsigned i=0;i<plan.packets(s);i++) {
        auto prior=sim.ctl.draft().preview();
        uint32_t now=uint32_t(fixture::timeUs(i)/1000);
        assert(sim.writer.receiving(sim.ctl.band.epoch,now));
        assert(sim.band.packet(generator.next(i),now));
        auto r=sim.writer.pump(now);
        if(r.gate!=emg::Gate::Pass) {
            ++blocked;
            assert(!r.added && r.prediction.id==-1 && sim.ctl.draft().preview().view()==prior.view());
        }
    }
    assert(sim.ctl.draft().preview().view()==U"한글");
    assert(blocked==6 && sim.writer.stats.blocked==6 && sim.writer.stats.classified==6);
    assert(!sim.attempts && !sim.ctl.pending());
    sim.ctl.disable();
    assert(!sim.writer.active() && !sim.ctl.draft().size());
}

int main() {
    positionTests();
    streamTest();
    Schedule plan{24};
    for(unsigned i=0;i<plan.count;i++) plan.ids[i]=uint8_t(i);
    Settings s;
    Classifier classifier(check::trained);
    Protection guard;
    auto run=[&](Settings settings) {
        Result r;
        unsigned count=0;
        auto inspect=[&](const Packet& p,const emg::Reading&) {
            assert(p.seq==count++ && p.us==fixture::timeUs(p.seq));
        };
        assert(evaluate(plan,settings,r,[&](const Features& x){ return classifier.predict(x); },inspect,&guard));
        assert(count==plan.packets(settings));
        assert(r.correct+r.wrong+r.rejected+r.missed==24);
        assert(r.acceptedExtra<=r.extra);
        return r;
    };
    const auto clean=run(s);
    assert(clean.correct==24 && clean.aligned());
    assert(guard.correct==24 && guard.alignment.eighths()==0);
    for(unsigned duration:{32,55,82}) for(unsigned rotation:{25,50,75,100}) {
        s.duration=duration;s.rotation=rotation;
        run(s);
        assert(guard.alignment.ready() && guard.alignment.eighths()==int(rotation*8/100));
        assert(guard.correct==24 && !guard.acceptedExtra);
    }
    s.duration=55;
    s.rotation=100;
    auto rotated=run(s);
    assert(rotated.wrong>0 && clean.fingerprint!=rotated.fingerprint);
    s={};s.motion=50;
    assert(run(s).extra>0);
    assert(guard.correct==24 && guard.blockedExtra && !guard.acceptedExtra);
    s={50,50,50,50,50,50};
    run(s);
    assert(!guard.alignment.ready() && !guard.correct && !guard.wrong && !guard.acceptedExtra);
    s={100,100,100,100,100,100,50,0,96,7,UINT32_MAX};
    assert(run(s).fingerprint==run(s).fingerprint);
    s.duration=97;
    assert(!s.valid());
    s={};
    auto start=plan.start(2,s);
    auto us=fixture::timeUs;
    assert(match(plan,s,{us(start),us(start+s.duration)})==2);
    assert(match(plan,s,{us(start),us(start+4)})==-1);
    assert(match(plan,s,{us(start-30),us(start-2)})==-1);
    assert(match(plan,s,{us(start),us(start+3*s.duration)})==-1);
    std::cout<<"PASS  channel alignment, motion rejection, guarded DataX → 한글, packet clock and no HID\n";
}
