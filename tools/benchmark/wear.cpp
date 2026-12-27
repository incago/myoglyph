// One synthetic experiment per input line. Only G5S models marked mock are allowed.
#include "../simulator/wear.hpp"
#include "../simulator/portable.hpp"
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
using namespace bridge;
int main(int argc,char **argv) {
    if(argc!=1 && argc!=2) return 2;
    const bool raw=argc==1;
    Portable model;
    if(!raw) {
        std::ifstream f(argv[1],std::ios::binary);
        uint8_t bytes[Portable::limit+1];
        f.read(reinterpret_cast<char*>(bytes),sizeof(bytes));
        if(!model.load(bytes,unsigned(f.gcount()),true) || !model.accepts(true)) return 5;
    }
    std::string line;
    while(std::getline(std::cin,line)) {
        std::istringstream input(line);
        wear::Settings s;
        wear::Schedule plan;
        if(!(input>>s.rotation>>s.spill>>s.fatigue>>s.contact>>s.noise>>s.motion
             >>s.hum>>s.notch>>s.duration>>s.channel>>s.seed>>plan.count) || plan.count>wear::limit) return 2;
        for(unsigned i=0;i<plan.count;i++) {
            unsigned id;
            if(!(input>>id) || id>=24) return 2;
            plan.ids[i]=uint8_t(id);
        }
        if(!(input>>std::ws).eof()) return 2;
        if(raw) {
            if(!plan.valid() || !s.valid()) return 2;
            wear::Generator generator(s,plan);
            for(unsigned seq=0;seq<plan.packets(s);++seq) {
                const auto p=generator.next(seq);
                std::cout<<p.seq<<' '<<p.us;
                for(auto v:p.adc) std::cout<<' '<<v;
                std::cout<<'\n';
            }
            continue;
        }
        wear::Result out;
        wear::Protection guard;
        if(!wear::evaluate(plan,s,out,[&](const Features& x){ return model.predict(x,true); },
                           [](const Packet&,const emg::Reading&){},&guard)) return 2;
        std::cout<<out.fingerprint<<' '<<out.correct<<' '<<out.wrong<<' '<<out.rejected<<' '
                 <<out.missed<<' '<<out.extra<<' '<<out.acceptedExtra<<' '<<out.faults<<'\n';
        std::cout<<int(guard.alignment.status())<<' '<<guard.alignment.eighths()<<' '<<guard.correct<<' '
                 <<guard.wrong<<' '<<guard.rejected<<' '<<guard.blocked<<' '<<guard.acceptedExtra<<' '
                 <<guard.blockedExtra<<' '<<guard.missed<<' '<<guard.extra<<' '<<guard.faults<<'\n';
        for(unsigned i=0;i<plan.count;i++) {
            auto &r=out.rows[i];
            std::cout<<r.start<<' '<<r.end<<' '<<r.prediction<<' '<<r.gap;
            std::cout<<' '<<guard.decisions[i]<<' '<<int(guard.gates[i]);
            for(auto v:r.features) std::cout<<' '<<int(v);
            std::cout<<'\n';
        }
    }
    return std::cin.eof()?0:2;
}
