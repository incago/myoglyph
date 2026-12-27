// Local bridge from lab.py. Only event metadata is written to stdout.
#include "diagnostics/emg_fixture.hpp"
#include <iostream>
#include <string_view>
using namespace bridge;
using namespace bridge::emg;

static void report(Event event,const char *source,uint64_t us,Segment s={},uint8_t faults=0) {
    if(event==Event::None) return;
    static constexpr const char *names[]={"none","ready","start","complete","short","long",
        "gap","clipped","flat","incomplete","unsupported"};
    std::cout<<"{\"source\":\""<<source<<"\",\"event\":\""<<names[unsigned(event)]
             <<"\",\"at_us\":"<<us;
    if(event==Event::Complete) {
        std::cout<<",\"start_us\":"<<s.startUs<<",\"end_us\":"<<s.endUs
                 <<",\"channel_mask\":"<<unsigned(s.channels)<<",\"peak_ratio\":"<<s.peakRatio;
    }
    if(faults) std::cout<<",\"fault_mask\":"<<unsigned(faults);
    std::cout<<"}\n";
}

int main(int argc,char **argv) {
    if(argc!=3) return 2;
    const std::string_view source=argv[1],notch=argv[2];
    if(source!="mock" && source!="recorded") return 2;
    Activity detector;
    if(!detector.begin(fixture::format,notch=="60"?60:notch=="50"?50:notch=="0"?0:1)) return 2;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    Packet p{};
    unsigned count=0;
    bool ready=false;
    for(;;) {
        if(source=="mock") {
            if(count==fixture::packets) break;
            p=fixture::signal(count,fixture::Pattern::Writing);
        } else {
            if(!(std::cin>>std::ws) || std::cin.eof()) break;
            if(!(std::cin>>p.seq>>p.us)) return 2;
            for(auto &v:p.adc) if(!(std::cin>>v)) return 2;
        }
        ++count;
        auto r=detector.push(p);
        ready|=r.event==Event::Ready;
        report(r.event,argv[1],p.us,r.segment,r.faults);
    }
    report(detector.finish(),argv[1],p.us);
    return ready ? 0 : 1;
}
