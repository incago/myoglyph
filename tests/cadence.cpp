#include "continuous.hpp"
#include <cassert>
#include <iostream>
using namespace bridge;

// Replay every ordered pair, including repeated letters. Only the generator
// sees the prompt, duration and rest; the decoder consumes the packet stream.
static bool pairTest(unsigned a,unsigned b,unsigned duration,unsigned pause,emg::Cadence pace) {
    demo::Continuous sim;
    assert(sim.begin(emg::Alignment::nominal(),pace));
    unsigned hits=0,segments=0;
    auto feed=[&](unsigned id,unsigned n,unsigned seed) {
        for(unsigned i=0;i<n && sim.writer.active();++i) {
            auto r=sim.step(id,i,n,seed);
            if(r.event!=emg::Event::Complete) continue;
            unsigned expected=segments==0?a:b;
            unsigned start=80+segments*(duration+pause);
            if(r.added && r.prediction.id==int(expected) &&
               r.segment.startUs==fixture::timeUs(start) &&
               r.segment.endUs>=fixture::timeUs(start+duration) &&
               r.segment.endUs<=fixture::timeUs(start+duration+1)) ++hits;
            ++segments;
        }
    };
    unsigned seed=50231+2*(24*a+b)+duration*2048;
    feed(24,80,0);
    feed(a,duration,seed);
    feed(24,pause,0);
    feed(b,duration,seed+1);
    feed(24,40,0);
    assert(!sim.attempts && !sim.ctl.pending());
    if(pause==3 && pace==emg::Cadence::Rapid)
        assert(!sim.writer.active() && !sim.writer.stats.classified && !sim.ctl.draft().size());
    return hits==2 && segments==2 && sim.writer.active();
}

int main() {
    using emg::Cadence;
    unsigned joined=0;
    for(unsigned duration:{32,55,82})
        for(unsigned a=0;a<24;a++)
            for(unsigned b=0;b<24;b++)
                joined+=pairTest(a,b,duration,0,Cadence::Joined);
    std::cout<<"joined rest 0 packets: "<<joined<<"/1728 pairs"<<std::endl;
    assert(joined==1728);
    for(auto pace:{Cadence::Standard,Cadence::Rapid}) {
        for(unsigned pause:{3,6,12}) {
            unsigned correct=0;
            for(unsigned duration:{32,55,82})
                for(unsigned a=0;a<24;a++)
                    for(unsigned b=0;b<24;b++)
                        correct+=pairTest(a,b,duration,pause,pace);
            std::cout<<(pace==Cadence::Rapid?"rapid":"standard")<<" rest "<<pause
                     <<" packets: "<<correct<<"/1728 pairs"<<std::endl;
            const bool split=pause==12 || (pause==6 && pace==Cadence::Rapid);
            assert(correct==(split?1728u:0u));
        }
    }
}
