#include "diagnostics/emg_fixture.hpp"
#include "trial.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace bridge;
using namespace bridge::emg;
using namespace bridge::fixture;

float gain(unsigned hz,unsigned notch) {
    Filter filter;
    double energy=0;
    for(unsigned i=0;i<4096;i++) {
        auto x=uint16_t(30000+2000*std::sin(6.283185307179586*hz*i/2048));
        float v=filter.push(x,notch);
        if(i>=2048) energy+=v*v;
    }
    return float(std::sqrt(energy/1024)/2000);
}
void filters() {
    assert(gain(3,0)<.03f && gain(900,0)<.05f);
    assert(gain(160,60)>.98f && gain(160,60)<1.01f);
    for(auto hz:{50,60}) assert(gain(hz,0)>.97f && gain(hz,hz)<.005f);
    Activity a;
    assert(!a.begin({2000,8,16,16,0}) && a.push(quiet(0)).event==Event::Unsupported);
    assert(!a.begin(format,55));
    assert(a.begin(format));
    for(unsigned n=0;n<64;n++) {
        Activity::Samples filtered;
        auto p=quiet(n);
        for(unsigned j=3;j<128;j+=8) p.adc[j]+=2000;
        auto r=a.push(p,&filtered);
        assert(r.event==(n==63 ? Event::Ready : Event::None));
        for(float x:filtered) assert(std::isfinite(x) && std::abs(x)<20);
    }
    for(auto x:a.baseline()) assert(x>=2 && x<6);
}
void scenario(Pattern mode,unsigned hz,Event fault,unsigned expected) {
    Activity a;
    assert(a.begin(format,hz));
    std::vector<Segment> found;
    unsigned failures=0,starts=0;
    for(unsigned n=0;n<packets;n++) {
        if(mode==Pattern::Gap && n==230) continue;
        auto r=a.push(signal(n,mode,hz));
        if(r.event==Event::Start) ++starts;
        else if(r.event==Event::Complete) {
            assert(r.segment.endUs>r.segment.startUs && r.segment.peakRatio>Activity::on);
            assert(timeUs(n)-r.segment.endUs>=70000);
            found.push_back(r.segment);
        } else if(r.event!=Event::None && r.event!=Event::Ready) {
            ++failures;
            assert(r.event==fault);
            if(fault==Event::Clipped) assert(r.faults==8);
            if(fault==Event::Flat) assert(r.faults==32);
        }
    }
    assert(a.finish()==Event::None && a.state()==State::Disabled);
    assert(found.size()==expected && failures==unsigned(fault!=Event::None));
    if(mode==Pattern::Writing) {
        const unsigned start[]={96,210,350}, end[]={136,264,412}, masks[]={2,40,1};
        assert(starts==3);
        for(unsigned i=0;i<3;i++) {
            assert(found[i].startUs==timeUs(start[i]) && found[i].channels==masks[i]);
            assert(found[i].endUs>=timeUs(end[i]) && found[i].endUs<=timeUs(end[i]+10));
        }
    } else if(expected==2) {
        assert(found[0].startUs==timeUs(96) && found[1].startUs==timeUs(350));
    } else if(mode==Pattern::Rest) assert(!starts);
}
void interrupted() {
    for(int problem=0;problem<6;problem++) {
        Activity a;
        a.begin(format);
        for(unsigned n=0;n<120;n++) a.push(signal(n,Pattern::Writing));
        assert(a.state()==State::Active);
        if(problem==0) { assert(a.finish()==Event::Incomplete); continue; }
        auto p=quiet(120);
        if(problem==1) p.seq--;
        if(problem==2) p.seq-=5;
        if(problem==3) p.us-=1000;
        if(problem==4) p.us+=1000;
        if(problem==5) p.us=0;
        auto r=a.push(p);
        assert(r.event==Event::Gap && a.state()==State::Calibrating);
        for(unsigned i=0;i<64;i++) {
            auto after=a.push(quiet(i));
            assert(after.event==(i==63 ? Event::Ready : Event::None));
        }
    }
    for(unsigned hz:{0,50,60}) {
        Activity a;
        a.begin(format,hz);
        for(unsigned n=0;n<220;n++) {
            auto p=signal(n,Pattern::Rest,hz);
            if(n==130) p.adc[16]=65535;
            auto r=a.push(p);
            assert(r.event!=Event::Start && r.event!=Event::Complete);
        }
    }
    Activity a;
    a.begin(format);
    bool rejected=false;
    for(unsigned i=0;i<190;i++) {
        auto r=a.push(signal(i,i<102 ? Pattern::Writing : Pattern::Rest));
        if(r.event==Event::Short) rejected=true;
        assert(r.event!=Event::Complete);
    }
    assert(rejected);
}
void trials() {
    MockTrial trial;
    for(unsigned label=0;label<=24;label++) {
        trial.begin();
        for(unsigned n=0;n<64;n++) {
            auto p=quiet(n);
            if(n/8>=3*(label/8) && n/8<3*(label/8)+2)
                for(unsigned i=label%8;i<128;i+=8) p.adc[i]+=noise(88000+n*128+i,220);
            trial.push(p,n);
        }
        assert(trial.finish()==(label<24));
    }
}
int main(){
    filters(); interrupted(); trials();
    for(unsigned hz:{0,50,60}) {
        scenario(Pattern::Writing,hz,Event::None,3);
        scenario(Pattern::Rest,hz,Event::None,0);
    }
    scenario(Pattern::Gap,60,Event::Gap,2);
    scenario(Pattern::Clip,60,Event::Clipped,2);
    scenario(Pattern::Stuck,60,Event::Flat,2);
    scenario(Pattern::Sustained,60,Event::Long,0);
    std::printf("PASS  EMG filters / RMS / segmentation / faults / 24 synthetic clips · state %zu bytes\n",sizeof(Activity));
}
