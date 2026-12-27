#include "diagnostics/live_check.hpp"
#include "continuous.hpp"
#include "diagnostics/stroke_check.hpp"
#include <cassert>
#include <iostream>
using namespace bridge;
static void joinedTest() {
    demo::Continuous sim;
    auto prepare=[&]() {
        assert(sim.begin(emg::Alignment::nominal(),emg::Cadence::Joined));
        for(unsigned i=0;i<80;i++) sim.step(24,0,0,0);
    };
    prepare();
    unsigned k=0;
    // Unseen speeds change at every letter, with no intervening idle packet.
    for(unsigned duration:{33,78,49,67,44,83}) {
        unsigned id=symbols.find(U"ㅎㅏㄴㄱㅡㄹ"[k]);
        for(unsigned i=0;i<duration;i++) {
            auto r=sim.step(id,i,duration,93457+k);
            assert(r.added==(i+1==duration));
            if(r.added) assert(r.prediction.id==int(id));
        }
        ++k;
    }
    assert(sim.ctl.draft().preview().view()==U"한글" && !sim.attempts);
    for(unsigned fault:{0,1,2}) {
        prepare();
        for(unsigned i=0;i<40 && sim.writer.active();i++) {
            // A full quiet packet in the first phase, a gap or clipped ADC.
            const bool damaged=i==12;
            sim.step(damaged && !fault?24:0,i,55,7777,damaged?fault:0);
        }
        assert(!sim.writer.active() && !sim.writer.stats.classified && !sim.attempts);
    }
    emg::Strokes strokes;
    Features x{};
    assert(strokes.begin(fixture::format,60,true,emg::Cadence::Joined));
    for(unsigned i=0;i<80;i++) strokes.push(fixture::quiet(i),x);
    for(unsigned i=0;i<10;i++) strokes.push(fixture::stroke(80+i,0,i,55,35),x);
    assert(strokes.finish()==emg::Event::Incomplete);
}

static void irregularTest() {
    demo::Continuous sim;
    for(auto shape:{fixture::Shape::Skew,fixture::Shape::Overlap,fixture::Shape::Mixed,fixture::Shape::NoFade}) {
        assert(sim.begin(emg::Alignment::nominal(),emg::Cadence::Irregular));
        unsigned added=0,k=0;
        uint64_t start=80;
        auto step=[&](unsigned id,unsigned pos,unsigned duration) {
            if(!sim.writer.active()) return;
            auto r=sim.step(id,pos,duration,113+k,0,shape);
            if(r.event!=emg::Event::Complete) return;
            assert(added<6 && r.added);
            assert(r.prediction.id==int(symbols.find(U"ㅎㅏㄴㄱㅡㄹ"[added])));
            assert(r.segment.startUs==fixture::timeUs(start));
            assert(r.segment.endUs==fixture::timeUs(sim.seq-1));
            start=sim.seq-1;
            ++added;
        };
        for(unsigned i=0;i<80;i++) step(24,0,0);
        for(unsigned duration:{33,78,49,67,44,83}) {
            for(unsigned i=0;i<duration;i++)step(symbols.find(U"ㅎㅏㄴㄱㅡㄹ"[k]),i,duration);
            ++k;
        }
        for(unsigned i=0;i<40;i++)step(24,0,0);
        if(shape==fixture::Shape::NoFade)
            assert(!sim.writer.active() && !sim.ctl.draft().size() && !added);
        else assert(sim.writer.active() && added==6 && sim.ctl.draft().preview().view()==U"한글");
        assert(!sim.attempts && !sim.ctl.pending());
    }
}

static void learnedTest() {
    emg::Strokes detector;
    assert(!detector.begin(fixture::format,60,true,emg::Cadence::Learned));
    const emg::BoundaryNode reject[]={{255,0,0,0}};
    const emg::BoundaryTree blocked{reject,1,128};
    demo::Continuous sim;
    for(unsigned run=0;run<4;run++) {
        assert(sim.begin(emg::Alignment::nominal(),emg::Cadence::Learned));
        if(!run)assert(sim.writer.begin(fixture::format,0,emg::Alignment::nominal(),
                                       emg::Cadence::Learned,&blocked));
        unsigned edges=0;
        for(unsigned i=0;i<80;i++)sim.step(24,0,0,0);
        for(unsigned j=0;j<6;j++) {
            for(unsigned i=0;i<55 && sim.writer.active();i++) {
                unsigned fault=run>=2 && j==1 && i==13 ? run-1:0;
                auto r=sim.step(symbols.find(U"ㅎㅏㄴㄱㅡㄹ"[j]),i,55,113+j,fault,fixture::Shape::NoFade);
                edges+=r.learnedEdge;
            }
        }
        if(sim.writer.active())sim.step(24,0,0,0);
        if(run==1)assert(edges==5 && sim.ctl.draft().preview().view()==U"한글");
        else assert(!sim.writer.active() && !sim.ctl.draft().size());
        assert(!sim.attempts && !sim.ctl.pending());
    }
}

static void habitTest() {
    Calibrated<Weights,2> weights{};
    weights.network.labels=2;
    weights.network.ids[1]=1;
    weights.prototypes.centers[64]=127;
    const Classifier calibrated(weights);
    assert(calibrated.permitsRunner(0,{}));
    assert(!calibrated.permitsRunner(1,{}));
    Habits habits;
    Features x{};
    x[0]=127;
    Prediction p{0,1,20,1};
    assert(habits.choose(p,x,400)==0);
    habits.patterns[0]={x,750};
    habits.patterns[1]={x,400};
    assert(habits.choose(p,x,400)==1);
    assert(habits.choose(p,x,750)==0);
    assert(habits.choose(p,x,120)==0);
    assert(habits.choose({},x,400)==-1);
    p.gap=50;
    assert(habits.choose(p,x,400)==0);
    p.gap=20;
    habits.patterns[0].center.fill(90);
    habits.patterns[0].ms=400;
    assert(habits.choose(p,x,400)==1);
    x.fill(100);
    assert(habits.choose(p,x,400)==0);
}

// Use an ambiguous classifier to exercise the real transport and draft path.
static void personalStreamTest() {
    struct Ambiguous final:Engine {
        Prediction predict(const Features&) const override { return {0,1,20,1}; }
    } model;
    demo::Continuous sink;
    Controller ctl(sink);
    Handwriting writer(ctl,model);
    VirtualBand band(ctl,&writer);
    Habits profile;
    profile.patterns[0].ms=430;
    profile.patterns[0].center.fill(110);
    auto& target=profile.patterns[1];
    target.ms=430;
    for(unsigned i=0;i<8;i++) target.center[8*i+(i<4?1:2)]=105;
    ctl.host(1);
    ctl.setMode(Mode::Writing);
    for(int round=0;round<2;round++) {
        assert(band.connect(0) && ctl.arm(0));
        assert(writer.begin(fixture::format,0,emg::Alignment::nominal(),
                            emg::Cadence::Standard,nullptr,round?nullptr:&profile));
        unsigned seen=0;
        for(unsigned i=0;i<175;i++) {
            auto packet=i<80?fixture::quiet(i):fixture::stroke(i,1,i-80,55,123);
            auto now=uint32_t(packet.us/1000);
            assert(writer.receiving(ctl.band.epoch,now) && band.packet(packet,now));
            auto result=writer.pump(now);
            if(result.added) {
                assert(result.adapted==(round==0));
                ++seen;
            }
        }
        assert(seen==1 && ctl.draft().preview().view()==(round?U"ㄱ":U"ㄴ"));
        writer.stop();
        assert(!sink.attempts && !ctl.armed());
    }
}

static void sharedTest() {
    std::array<std::array<uint32_t,8>,90> rows{};
    for(auto& row:rows) row[1]=2000;
    rows.back()[1]=500;
    rows.back()[2]=1700;
    auto back=[&](unsigned ago)->const auto& { return rows.at(89-ago); };
    auto cut=[&](unsigned pace){return emg::estimateShared(back,90,20,1,2,pace).end;};
    assert(cut(38)>=27 && cut(38)<cut(0) && cut(0)<cut(68));
    rows.back()[1]=0;
    assert(!cut(0));

    for(unsigned fault:{0,1,2}) {
        demo::Continuous sim;
        assert(sim.begin(emg::Alignment::nominal(),emg::Cadence::Shared));
        for(unsigned i=0;i<80;i++) sim.step(24,0,0,0);
        unsigned estimates=0;
        for(unsigned j=0;j<6 && sim.writer.active();j++) {
            auto id=symbols.find(U"ㅂㅏㄴㅏㄴㅏ"[j]);
            for(unsigned i=0;i<55 && sim.writer.active();i++) {
                auto r=sim.step(id,i,55,113+j,j==1 && i==10?fault:0,fixture::Shape::NoFade);
                if(r.estimatedDelay) ++estimates;
            }
        }
        if(fault) {
            assert(!sim.writer.active() && !sim.ctl.armed() && !sim.ctl.draft().size());
        } else {
            for(unsigned i=0;i<40;i++) sim.step(24,0,0,0);
            assert(estimates==1 && sim.ctl.draft().preview().view()==U"바나나");
        }
        assert(!sim.attempts && !sim.ctl.pending());
    }
}

static void liveTest(const Habits& h) {
    using namespace check::habit;
    LiveProfile live;
    const auto &ref=h.patterns[0];
    Prediction good{0,1,60,1};
    for(int i=0;i<4;i++) assert(!live.observe(h,good,ref.center,ref.ms*3/2));
    assert(!live.observe(h,{},ref.center,ref.ms));
    for(int i=0;i<4;i++) assert(!live.observe(h,good,ref.center,ref.ms*3/2));
    assert(live.observe(h,good,ref.center,ref.ms*3/2));
    assert(live.permille()==1150);
    for(int i=0;i<40;i++) live.observe(h,good,ref.center,ref.ms*2);
    assert(live.permille()==1600);
    for(int i=0;i<40;i++) live.observe(h,good,ref.center,ref.ms*6/10);
    assert(live.permille()==700 && live.normalized(49)==49);
    for(int i=0;i<20;i++) live.observe(h,{0,1,29,1},ref.center,ref.ms);
    assert(live.permille()==700);

    for(int shift:{-16,-8,-4,0,4,8,16}) {
        auto fit=refit(h,shift,shift);
        assert(fit.ready() && (fit.eighths()==shift || (std::abs(shift)<8 && !fit.eighths())));
        auto r=replay(h,fit,shift,150);
        assert(r.total==48 && r.live>=32 && r.scale>1000 && r.updates);
        if(std::abs(shift)>=8) assert(r.aligned>r.fixed);
        assert(r.live>=r.fixed);
        assert(!refit(h,shift,shift+8).ready());
    }
    assert(!refit(Habits{},4,4).ready());
    emg::Prompts a{},b{};
    for(unsigned i=0;i<6;i++) {
        unsigned id=symbols.find(U"ㅎㅏㄴㄱㅡㄹ"[i]);
        a[i]=moved(samples[id].x,8);
        b[i]=moved(samples[id+24].x,8);
    }
    demo::Continuous sim;
    assert(sim.begin(emg::Alignment::nominal(),emg::Cadence::Standard,&h,true));
    assert(sim.writer.recalibrate(a,b));
    for(unsigned n=0;n<80;n++) sim.step(24,0,0,0);
    // Shift every ADC row by a channel. A stale nominal fit reads the wrong jamo.
    for(unsigned n=0;n<95;n++) {
        auto packet=n<55?fixture::stroke(sim.seq,0,n,55,123):fixture::quiet(sim.seq);
        for(unsigned t=0;t<128;t+=8)
            std::rotate(packet.adc.begin()+t,packet.adc.begin()+t+7,packet.adc.begin()+t+8);
        auto now=sim.now();
        ++sim.seq;
        assert(sim.writer.receiving(sim.ctl.band.epoch,now) && sim.band.packet(packet,now));
        sim.writer.pump(now);
        if(n==20) assert(!sim.writer.recalibrate(a,b));
    }
    assert(sim.ctl.draft().preview().view()==U"ㄱ");
    assert(!sim.writer.recalibrate(a,a));
    assert(!sim.writer.active() && !sim.ctl.armed() && !sim.ctl.draft().size() && !sim.attempts);
}

int main() {
    using namespace check::habit;
    PortableHabits profile;
    assert(profile.load(packed,sizeof(packed),modelID,demoWriter,true));
    liveTest(profile.value);
    auto scores=compare(profile.value);
    assert(check::continuous(&profile.value));
    assert(scores.total==96 && scores.fixed && !scores.harmed);
    assert(!profile.load(packed,sizeof(packed),modelID,demoWriter,false));
    assert(!profile.count && !profile.value.typicalMs());
    sharedTest();
    personalStreamTest();
    habitTest();
    learnedTest();
    irregularTest();
    joinedTest();
    assert(check::continuous());
    demo::Continuous sim;
    auto prepare=[&]() {
        assert(sim.begin());
        for(int i=0;i<80;i++) sim.step(24,0,0,0);
        assert(sim.writer.stats.classified==0 && sim.writer.active());
    };
    prepare();
    unsigned seed=113;
    auto write=[&](unsigned id,unsigned duration) {
        auto count=sim.writer.stats.accepted;
        for(unsigned i=0;i<duration;i++) sim.step(id,i,duration,seed);
        for(unsigned i=0;i<40;i++) sim.step(24,0,0,0);
        ++seed;
        assert(sim.writer.stats.accepted==count+1);
    };
    for(auto ch:std::u32string_view(U"ㅎㅏㄴㄱㅡㄹ")) write(symbols.find(ch),36+seed%36);
    assert(sim.ctl.draft().preview().view()==U"한글" && sim.attempts==0);
    assert(sim.band.stream.stats.frames==1+sim.seq && sim.writer.stats.classified==6);
    assert(sim.ctl.confirm(sim.ctl.band.epoch,sim.now()));
    sim.writer.pump(sim.now());
    assert(!sim.writer.active() && sim.ctl.pending()==6 && !sim.attempts);
    for(unsigned duration:{32,55,82}) {
        prepare();
        for(unsigned id=0;id<24;id++) {
            write(id,duration);
            assert(sim.ctl.draft().preview().view()==symbols.substr(id,1));
            sim.ctl.cancel();
        }
        assert(!sim.attempts);
    }
    for(unsigned fault:{1,2}) {
        prepare();
        write(0,50);
        for(unsigned i=0;i<16;i++) sim.step(1,i,45,7,i==12?fault:0);
        assert(!sim.writer.active() && !sim.ctl.armed() && !sim.ctl.draft().size());
    }
    prepare();
    // No further input callbacks. Poll even when there is nothing to pump.
    const uint32_t last=uint32_t((sim.seq-1)*1000/128);
    const auto prior=sim.ctl.band.epoch;
    assert(sim.ctl.edit(U'한',prior,sim.now()));
    assert(sim.writer.receiving(prior,last+200)); // no decoded packet
    assert(sim.writer.pump(last+249).event==emg::Event::None);
    assert(sim.writer.pump(last+250).event==emg::Event::Gap);
    assert(sim.writer.stats.silence==1 && !sim.writer.active() && !sim.ctl.armed());
    assert(!sim.ctl.draft().size() && !sim.writer.queued() && !sim.attempts);
    assert(sim.ctl.band.tick(last+1250) && sim.band.connect(last+1250));
    assert(!sim.ctl.armed() && !sim.writer.receiving(prior,last+1251));
    prepare();
    assert(!sim.writer.receiving(sim.ctl.band.epoch,last+250));
    assert(sim.writer.stats.silence==1 && !sim.attempts);
    prepare();
    for(int i=0;i<32;i++) sim.step(24,0,0,0,1);
    assert(sim.writer.stats.silence==1 && !sim.writer.active() && !sim.attempts);
    prepare();
    // A rapid disable/re-arm in the same transport epoch invalidates queued input.
    assert(sim.ctl.arm(sim.now()));
    assert(!sim.writer.receiving(sim.ctl.band.epoch,sim.now()));
    prepare();
    const auto id=sim.ctl.band.epoch;
    assert(!sim.writer.receiving(id-1,sim.now()));
    assert(sim.writer.receiving(id,sim.now()));
    for(unsigned i=0;i<9;i++) assert(sim.band.packet(fixture::quiet(sim.seq++),650));
    assert(!sim.ctl.armed() && !sim.writer.queued() && sim.writer.stats.overflow==1);
    prepare();
    assert(sim.writer.receiving(sim.ctl.band.epoch,625));
    assert(sim.band.packet(fixture::quiet(sim.seq),625));
    assert(sim.writer.pump(726).event==emg::Event::Gap && !sim.ctl.armed());
    std::cout<<"PASS  continuous strokes, 24 jamo x 3 speeds, 한글, no HID, faults, overflow, stale. State "
             <<sizeof(Handwriting)<<" B\n";
}
