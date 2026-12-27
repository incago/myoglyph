#pragma once
#include "virtual_band.hpp"
#include "writer_style.hpp"
#include "irregular.hpp"
#include "inference_engine/handwriting.hpp"
#include "diagnostics/stroke_check.hpp"
#include "inference_engine/cnn.hpp"
namespace bridge::demo {

// Independent sandbox. Even an accidental send cannot reach the main controller.
struct Continuous final: Sink {
    Controller ctl{*this};
    // Snapshot the exact features seen by the classifier in this local lab.
    struct Capture final: Engine {
        Classifier<TemporalWeights> base{check::trained};
        mutable Features last{};
        Prediction predict(const Features& x) const override {
            last=x;
            return base.predict(x);
        }
        bool permitsRunner(int id,const Features& x) const override { return base.permitsRunner(id,x); }
    } model;
    Handwriting writer{ctl,model};
    VirtualBand band{ctl,&writer};
    uint64_t seq=0;
    unsigned attempts=0;
    bool send(const Report&) override { ++attempts; return false; }
    uint32_t now() const { return uint32_t(seq*1000/128); }
    bool begin(const emg::Alignment& position=emg::Alignment::nominal(),
               emg::Cadence pace=emg::Cadence::Standard,const Habits* profile=nullptr,bool adaptive=false) {
        model.last={};
        seq=attempts=0;
        ctl.host(1);
        ctl.setMode(Mode::Writing);
        writer.stats={};
        return band.connect(0) && ctl.arm(0) && writer.begin(fixture::format,0,position,pace,&check::boundaryTree,profile,adaptive);
    }
    Handwriting::Result step(unsigned id,unsigned i,unsigned duration,unsigned seed,unsigned fault=0,
                             fixture::Shape shape=fixture::Shape::Regular,unsigned style=0) {
        const uint32_t ms=now();
        auto p=fixture::irregular(seq++,id,i,duration,seed,shape);
        if(style && id<24) writerStyle(p,style,i,duration,seed);
        if(fault==1) return writer.pump(ms); // Keep polling through packet loss.
        if(fault==2) for(unsigned j=0;j<128;j+=8) p.adc[j]=65535;
        if(!writer.receiving(ctl.band.epoch,ms) || !band.packet(p,ms)) {
            writer.stop();
            return {emg::Event::Gap};
        }
        return writer.pump(ms);
    }
};
}
