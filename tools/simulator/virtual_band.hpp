#pragma once
// Host and browser fixtures only. No radio or real HID sink is linked here.
#include "input_controller/controller.hpp"
#include "neural_band/stream.hpp"
#include "trial.hpp"

namespace bridge {
class VirtualBand final : public band::Listener {
    Controller &ctl;
    band::Listener *continuous;
    uint32_t now=0;
    uint64_t gestureSeq=0, batchSeq=0;
    Window window;
    MockTrial trial;
    uint64_t firstBatch=0;
    static constexpr Format format{2048,8,16,16,0};

    void gesture(Gesture g,band::Stamp,uint32_t arrival) override {
        ctl.event(ctl.band.epoch,size_t(g),arrival,now);
    }
    void emg(const Packet &p) override {
        if(continuous) { continuous->emg(p); return; }
        window.push(p);
        trial.push(p,unsigned(p.seq-firstBatch));
    }

    struct Frame {
        uint8_t data[300]{};
        size_t size=8;
        void number(uint64_t n) {
            while(n>=128) { data[size++]=uint8_t(n)|128; n>>=7; }
            data[size++]=uint8_t(n);
        }
        Frame(uint8_t channel,uint32_t type,uint64_t seq,uint64_t us) {
            data[3]=channel;
            for(int i=0;i<4;i++) data[4+i]=uint8_t(type>>(24-8*i));
            number(8); number(seq); number(16); number(us);
        }
        band::Bytes bytes() {
            data[0]=0x80|uint8_t((size-4)>>8);
            data[1]=uint8_t(size-4);
            return {data,size};
        }
    };
    bool deliver(band::Bytes b,uint32_t age=0) {
        const auto id=ctl.band.epoch;
        return stream.receive(id,{b.data,2},now-age) &&
               stream.receive(id,{b.data+2,b.size-2},now);
    }
public:
    band::Stream stream;
    explicit VirtualBand(Controller &c,band::Listener *listener=nullptr):ctl(c),continuous(listener),stream(c.band,*this) {}
    bool connect(uint32_t ms,bool accept=true) {
        ctl.disable();
        now=ms;
        auto &b=ctl.band;
        if(b.stage!=Stage::Scanning) b.scan();
        if(!b.found() || !b.select(true) || !b.connected(b.epoch) ||
           !b.authenticated(b.epoch,true) || !stream.begin(b.epoch,ms,format).size) return false;
        uint8_t ack[]={0x80,16,0,5,2,0,3,0x15, 8,3,16,uint8_t(accept),42,6,24,1,48,1,64,1};
        gestureSeq=batchSeq=0;
        return deliver({ack,sizeof(ack)}) && b.ready();
    }
    bool input(unsigned i,uint32_t ms,uint32_t age=0) {
        if(!ctl.band.ready() || i>=names.size()) return false;
        // Pinch and dial are local mapping tests, without a verified wire code.
        if(i>=size_t(Gesture::Pinch)) return ctl.event(ctl.band.epoch,i,ms-age,ms);
        static constexpr uint8_t fingers[]={2,3,2,3,1,1,1,1,2};
        static constexpr uint8_t actions[]={3,3,4,4,8,9,6,7,0};
        now=ms;
        Frame f(11,band::Button,++gestureSeq,uint64_t(ms)*1000);
        f.number(24); f.number(fingers[i]); f.number(32); f.number(actions[i]);
        if(i==size_t(Gesture::Hold)) { f.number(40); f.number(3); }
        auto before=ctl.sent;
        return deliver(f.bytes(),age) && ctl.sent!=before;
    }
    bool packet(const Packet &p,uint32_t ms) {
        if(!continuous || !ctl.band.ready()) return false;
        now=ms;
        return transmit(p.seq,p.us,p.adc.data());
    }
    bool samples(const uint16_t *adc,int missing,uint32_t ms,Features &features) {
        if(continuous || !ctl.band.ready()) return false;
        now=ms;
        window.start(format);
        firstBatch=batchSeq;
        trial.begin();
        for(int i=0;i<64;i++) {
            auto seq=batchSeq++;
            if(i!=missing && !transmit(seq,seq*1000000/128,adc+i*128)) return false;
        }
        return trial.finish() && window.finish(features);
    }
private:
    bool transmit(uint64_t seq,uint64_t us,const uint16_t *adc) {
        Frame f(12,band::Emg,seq,us);
        f.number(26); f.number(256);
        for(unsigned j=0;j<128;j++) {
            f.data[f.size++]=uint8_t(adc[j]);
            f.data[f.size++]=uint8_t(adc[j]>>8);
        }
        return deliver(f.bytes());
    }
};
}
