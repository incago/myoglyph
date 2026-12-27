#include "../simulator/writer_style.hpp"
// Strict text adapter for the local lab. Optional read-only G5S1 model, no radio or HID.
#include "emg_processor/stroke.hpp"
#include "emg_processor/alignment.hpp"
#include "diagnostics/stroke_fixture.hpp"
#include "../simulator/portable.hpp"
#include "hangul_input/composer.hpp"
#include "inference_engine/habits.hpp"
#include "inference_engine/latin.hpp"
#include <fstream>
#include <iostream>
#include <string_view>
using namespace bridge;

int main(int argc,char** argv) {
    bool protectedMode=false,personal=false,score=false,validate=false;
    unsigned style=0;
    for(int i=3;i<argc;i++) {
        const std::string_view arg=argv[i];
        if(arg=="--evaluate") validate=true;
        else if(arg=="--align") protectedMode=true;
        else if(arg=="--habits") personal=true;
        else if(arg=="--score") score=personal=true;
        else return 2;
    }
    if(argc<2) return 2;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    const std::string_view mode=argv[1];
    const bool english=mode=="english-mock" || mode=="english-recorded";
    const bool decode=argc>=3;
    Portable model;
    Latin latin;
    hangul::Draft draft;
    if(decode) {
        std::ifstream f(argv[2],std::ios::binary);
        uint8_t bytes[Portable::limit+1];
        f.read(reinterpret_cast<char*>(bytes),sizeof(bytes));
        if(english) {
            if(!latin.decode(bytes,unsigned(f.gcount()),mode=="english-mock") || personal || protectedMode) return 5;
        } else if(!model.load(bytes,unsigned(f.gcount()),true) || !model.accepts(mode=="mock")) return 5;
    }
    emg::Alignment position;
    if(protectedMode) {
        emg::Prompts reference,current;
        for(auto *series:{&reference,&current}) for(auto& row:*series) for(auto& value:row) {
            int n;
            if(!(std::cin>>n) || n<0 || n>127) return 6;
            value=int8_t(n);
        }
        if(position.fit(reference,current)!=emg::Fit::Ready) return 6;
    }
    Habits habits;
    auto readFeatures=[](Features& x) {
        for(auto &v:x) {
            int n;
            if(!(std::cin>>n) || n<0 || n>127) return false;
            v=int8_t(n);
        }
        return true;
    };
    if(validate) {
        if(!english || !decode) return 2;
        Features x;
        while(readFeatures(x)) std::cout<<latin.predict(x).id<<"\n";
        return std::cin.eof()?0:2;
    }
    if(personal) for(auto& pattern:habits.patterns) {
        if(!(std::cin>>pattern.ms) || pattern.ms>1500 || !readFeatures(pattern.center))return 7;
    }
    auto choose=[&](Prediction p,const Features& x,unsigned ms) {
        auto id=habits.choose(p,x,ms);
        return id!=p.id && !model.permitsRunner(id,x)?p.id:id;
    };
    if(score) {
        unsigned ms;
        Features x;
        while(std::cin>>ms) {
            if(!readFeatures(x))return 7;
            auto p=model.predict(x,mode=="mock");
            std::cout<<p.id<<" "<<choose(p,x,ms)<<"\n";
        }
        return std::cin.eof()?0:7;
    }
    emg::Strokes strokes;
    if(!strokes.begin(fixture::format,60,protectedMode || english)) return 2;
    bool ready=false;
    unsigned count=0;
    auto feed=[&](const Packet& packet) {
        Features features{};
        const auto r=strokes.push(packet,features);
        switch(r.event) {
            case emg::Event::Complete:
                if(english) {
                    Features checked{};
                    if(emg::Alignment::nominal().apply(features,checked)!=emg::Gate::Pass) {
                        if(!decode) return false;
                        features={};
                    }
                }
                std::cout<<r.segment.startUs<<" "<<r.segment.endUs;
                if(decode) {
                    Features corrected;
                    auto gate=emg::Gate::Pass;
                    if(protectedMode) gate=position.apply(features,corrected);
                    Prediction prediction;
                    if(gate==emg::Gate::Pass)
                        prediction=english?latin.predict(features):model.predict(protectedMode?corrected:features,mode=="mock");
                    const int base=prediction.id;
                    if(personal && gate==emg::Gate::Pass)prediction.id=choose(prediction,protectedMode?corrected:features,
                        unsigned((r.segment.endUs-r.segment.startUs+500)/1000));
                    // An unrelated movement must leave the pending phrase intact.
                    if(gate==emg::Gate::Pass) {
                        if(prediction.id<0) {
                            if(!english) draft.clear();
                        }
                        else if(english) {
                            if(!draft.mixed(input::alphabet(latin.language())[prediction.id])) return false;
                        } else if(!draft.input(symbols[prediction.id])) return false;
                    }
                    char text[3*hangul::Text::limit+1]{};
                    draft.preview().utf8(text);
                    std::cout<<" "<<prediction.id<<" "<<prediction.gap;
                    if(protectedMode) std::cout<<" "<<position.eighths()<<" "<<int(gate);
                    if(personal) std::cout<<" "<<base;
                    std::cout<<" "<<text;
                } else for(auto v:features) std::cout<<" "<<int(v);
                std::cout<<'\n';
                ++count;
                return true;
            case emg::Event::Ready: ready=true; return true;
            case emg::Event::Start:
            case emg::Event::None: return true;
            default: return false;
        }
    };
    if(mode=="mock" || mode=="english-mock") {
        if(!(std::cin>>style) || style>2)return 2;
        uint64_t seq=0;
        for(;seq<80;seq++) if(!feed(fixture::quiet(seq))) return 3;
        unsigned id,duration,seed;
        while(std::cin>>id) {
            if(!(std::cin>>duration>>seed) || id>=(english?46u:24u) || duration<16 || duration>144) return 2;
            for(unsigned i=0;i<duration;i++,seq++) {
                auto p=english?fixture::english(seq,id,i,duration,seed):fixture::stroke(seq,id,i,duration,seed);
                demo::writerStyle(p,style,i,duration,seed);
                if(!feed(p))return 3;
            }
            for(int i=0;i<40;i++,seq++) if(!feed(fixture::quiet(seq))) return 3;
        }
    } else if(mode=="recorded" || mode=="english-recorded") {
        Packet p{};
        while(std::cin>>p.seq) {
            if(!(std::cin>>p.us)) return 2;
            for(auto &v:p.adc) if(!(std::cin>>v)) return 2;
            if(!feed(p)) return 3;
        }
    } else return 2;
    return ready && count && std::cin.eof() && strokes.finish()==emg::Event::None ? 0 : 4;
}
