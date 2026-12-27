// Accelerated virtual time. Not a battery measurement or a radio test.
#include "continuous.hpp"
#include "display_ui/view.hpp"
#include "power_manager/policy.hpp"
#include <cassert>
#include <iostream>
using namespace bridge;

struct Count final: Sink {
    unsigned reports=0;
    bool send(const Report& r) override {
        if(reports++%2) assert(r.data==r.release().data);
        return true;
    }
};
int main() {
    constexpr unsigned seconds=3600;
    Count sink;
    Controller ctl(sink);
    VirtualBand band(ctl);
    ctl.host(7);
    ctl.setMode(Mode::Gesture);
    assert(ctl.mapping.assign(0,"click"));
    uint32_t now=0;
    unsigned reconnects=0;
    // Ten hours with a reconnect every five minutes, fresh arm every 30s.
    for(unsigned s=0;s<10*seconds;s++,now+=1000) {
        if(s%300==0) {
            if(s) { ctl.band.lost(now-1); ctl.tick(now); ++reconnects; }
            assert(band.connect(now) && !ctl.armed());
        }
        if(s%30==0) {
            ctl.tick(now);
            assert(!ctl.armed() && ctl.arm(now));
        }
        assert(band.input(0,now));
        assert(!band.input(0,now+35));
        assert(!band.input(0,now+250,240));
    }
    assert(sink.reports==72000 && ctl.sent==36000 && !ctl.errors);
    demo::Continuous sim;
    uint64_t total=0;
    unsigned recognized=0;
    // Three hours of packet time including rest and re-calibration. Keep bursts
    // below the 30 s lock. Feed real 16x8 ADC payloads via split DataX frames.
    while(total<3*seconds*128) {
        assert(sim.begin());
        for(int n=0;n<80;n++) sim.step(24,0,0,0);
        for(unsigned i=0;i<24;i++) {
            unsigned id=(recognized+7)%24;
            for(unsigned n=0;n<55;n++) sim.step(id,n,55,113+id);
            for(unsigned n=0;n<40;n++) sim.step(24,0,0,0);
            assert(sim.ctl.draft().preview().view()==symbols.substr(id,1));
            sim.ctl.cancel();
            ++recognized;
        }
        assert(sim.writer.stats.classified==24 && sim.writer.stats.accepted==24);
        assert(!sim.attempts && !sim.writer.stats.overflow && sim.writer.stats.highWater==1);
        assert(sim.band.stream.stats.frames==sim.seq+1 && !sim.band.stream.stats.emgGaps);
        total+=sim.seq;
    }
    // Sample on the same nominal ticks as the device. No elapsed-time claim.
    BatterySchedule battery;
    unsigned reads=0;
    for(uint32_t t=0;t<seconds*1000;t+=t<30000?10:40)
        if(battery.due(t,t>=30000,false)) ++reads;
    assert(reads==62);
    Backlight light;
    stick::View a{},b{};
    unsigned changes=0;
    for(uint32_t t=0;t<seconds*1000;t+=150) {
        light.update(t,false,false);
        b.brightness=light.brightness();
        b.heapKB=t;
        if(!t || stick::changed(a,b)) { a=b; ++changes; }
    }
    assert(changes==3);
    light.update(UINT32_MAX,false,false);
    light.update(1,false,false);
    assert(light.asleep && light.update(2,true,false) && !light.asleep);
    b.brightness=light.brightness();
    assert(stick::changed(a,b));
    a=b;
    b.link.pin=1;
    assert(stick::changed(a,b));
    a=b; b.link.pin=0;
    assert(stick::changed(a,b));
    a=b; b.mode=Mode::Writing;
    assert(stick::changed(a,b));
    a=b; b.preview[0]='x';
    assert(stick::changed(a,b));
    std::cout<<"PASS  simulated 10h gestures, "<<reconnects<<" reconnects, 3h stroke stream, "
             <<total<<" packets, "<<recognized<<" jamo, idle battery reads "<<reads<<", idle display updates "<<changes<<"\n";
}
