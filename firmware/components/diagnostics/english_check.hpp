#pragma once
#include "stroke_fixture.hpp"
#include "emg_processor/stroke.hpp"
#include "emg_processor/alignment.hpp"
#include "inference_engine/latin.hpp"
#include "english_fixture.hpp"

namespace bridge::check {
static_assert(englishFixture[8]==1,"Only synthetic English fixtures");
struct EnglishTrial {
    Latin net;
    emg::Strokes detector;
    bool load() { return net.decode(englishFixture,sizeof(englishFixture),true); }
    // Input ID controls only the signal generator. Classification sees ADC only.
    int run(unsigned id,unsigned seed,bool drop=false,uint16_t* trace=nullptr) {
        if(id>=46 || !detector.begin(fixture::format,60,true)) return -1;
        int result=-1;
        unsigned completed=0;
        for(unsigned seq=0;seq<168;seq++) {
            auto p=seq<80?fixture::quiet(seq):fixture::english(seq,id,seq-80,48,seed);
            if(trace && seq>=72 && seq<136)
                std::copy(p.adc.begin(),p.adc.end(),trace+(seq-72)*128);
            if(drop && seq==100) continue;
            Features x{},corrected{};
            auto event=detector.push(p,x).event;
            if(event==emg::Event::Complete) {
                if(emg::Alignment::nominal().apply(x,corrected)!=emg::Gate::Pass) return -1;
                ++completed;
                result=net.predict(corrected).id;
            } else if(event!=emg::Event::None && event!=emg::Event::Start &&
                      event!=emg::Event::Ready) return -1;
        }
        return detector.finish()==emg::Event::None && completed==1?result:-1;
    }
};
}
