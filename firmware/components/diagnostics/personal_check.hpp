#pragma once
#include "stroke_fixture.hpp"
#include "emg_processor/stroke.hpp"
#include "emg_processor/alignment.hpp"
#include "inference_engine/personal.hpp"
#include "hangul_input/dubeol.hpp"

namespace bridge::check {
// Local synthetic G5S session. No radio, controller, keyboard or raw log.
template<class Store>
class PersonalTrial {
    models::Personal<Store> engine;
    emg::Strokes strokes;
    static constexpr std::u32string_view prompt=U"ㅎㅏㄴㄱㅡㄹ";
    uint32_t start=0;
    unsigned seq=0,completed=0,correct=0;
    const char* finish(const char* result) {
        running=false;
        strokes.finish();
        return result;
    }
public:
    bool running=false;
    explicit PersonalTrial(Store& store):engine(store,3) {}
    const char* begin(uint32_t now) {
        start=now;
        seq=completed=correct=0;
        running=engine.startStrokes(true) && strokes.begin(fixture::format,60,true);
        return running?"G5S testing / HID off":"Check USB mock G5S";
    }
    const char* tick(uint32_t now,bool safe) {
        if(!running || !safe) return finish("G5S stopped");
        const unsigned due=(now-start)*128/1000;
        if(due>seq+12) return finish("G5S timing error");
        while(seq<=due) {
            unsigned i=seq<80?0:(seq-80)/96;
            if(i>=prompt.size()) return finish(completed!=6?"G5S incomplete":
                correct==6?"G5S 6/6 OK":"G5S check labels");
            auto packet=seq<80?fixture::quiet(seq):
                fixture::stroke(seq,symbols.find(prompt[i]),(seq-80)%96,48,123+i);
            ++seq;
            Features x{},aligned{};
            auto event=strokes.push(packet,x).event;
            if(event==emg::Event::None || event==emg::Event::Start || event==emg::Event::Ready) continue;
            if(event!=emg::Event::Complete || i!=completed ||
               emg::Alignment::nominal().apply(x,aligned)!=emg::Gate::Pass)
                return finish("G5S signal error");
            Prediction p;
            int expected=int(symbols.find(prompt[i]));
            auto state=engine.evaluate(aligned,expected,p);
            if(state==models::Outcome::Recovered) return finish(engine.slot()?"G5S recovered B":"G5S recovered A");
            if(state==models::Outcome::Fault) return finish("G5S storage error");
            ++completed;
            if(p.id==expected) ++correct;
        }
        return "G5S testing / HID off";
    }
};
}
