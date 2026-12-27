#include "diagnostics/band_check.hpp"
#include "neural_band/port.h"
#include "neural_band/stream.hpp"
#include "../../tools/simulator/virtual_band.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace bridge;
using namespace bridge::band;
using Buffer=std::vector<uint8_t>;

static const Buffer ack={0x80,16,0x1c,5,2,0,3,0x15,8,3,16,1,42,6,24,1,48,1,64,1};
static const Buffer tap={0x80,12,0,11,2,0,2,13,8,1,16,1,24,2,32,3};
static void append(Buffer &bytes,const Buffer &other) {
    bytes.insert(bytes.end(),other.begin(),other.end());
}
struct Fixture final: Listener {
    BandLink link;
    Stream rx{link,*this};
    std::vector<Gesture> gestures;
    uint32_t arrival=0;
    unsigned gyroCount=0, orientationCount=0, batches=0;
    void gesture(Gesture g,Stamp,uint32_t when) override {
        gestures.push_back(g);
        arrival=when;
    }
    void gyro(std::array<int16_t,3> axes,Stamp stamp) override {
        assert(axes[0]==-1 && axes[1]==-32768 && axes[2]==513 && stamp.us==5);
        ++gyroCount;
    }
    void orientation(std::array<float,4> q,Stamp) override {
        assert(q[0]==1 && q[1]==0 && q[2]==0 && q[3]==0);
        ++orientationCount;
    }
    void emg(const Packet &p) override {
        assert(p.adc[0]==0xfeff && p.adc[127]==0);
        ++batches;
    }
    bool feed(const Buffer &bytes,uint32_t time=100) {
        return rx.receive(link.epoch,{bytes.data(),bytes.size()},time);
    }
    void start(uint32_t time=0,Format fmt={}) {
        link.scan();
        auto id=link.epoch;
        assert(link.found() && link.select(true) && link.connected(id));
        assert(!rx.begin(id,time).size && !feed(ack));
        assert(link.authenticated(id,true));
        assert(!link.ready() && !rx.begin(id-1,time).size);
        auto tx=rx.begin(id,time,fmt);
        assert(tx.size==30 && !rx.begin(id,time).size);
        unsigned n=0;
        DataX decoder;
        assert(decoder.feed(tx,time,[&](uint16_t ch,uint32_t kind,Bytes body,uint32_t) {
            assert(ch==0x8005 && kind==0x02000314 && body.data[1]==2+n);
            ++n;
            return true;
        }));
        assert(n==2);
    }
};
static void framing() {
    Buffer input=ack;
    append(input,tap);
    append(input,{0,8,0,11,8,2,16,2,24,3,32,4});
    for(size_t cut=0;cut<=input.size();cut++) {
        Fixture f;
        f.start();
        auto id=f.link.epoch;
        assert(f.rx.receive(id,{input.data(),cut},10));
        assert(f.rx.receive(id,{input.data()+cut,input.size()-cut},30));
        assert(f.rx.stats.frames==3 && f.link.ready());
        assert((f.gestures==std::vector<Gesture>{Gesture::Index,Gesture::DoubleMiddle}));
        assert(f.arrival==(cut>36 ? 10 : 30));
    }
    Fixture f;
    f.start();
    assert(f.feed(tap) && f.gestures.empty());
    for(auto byte:input) assert(f.feed({byte}));
    assert(f.gestures.size()==2);
    assert(f.feed(tap) && f.rx.stats.duplicates==1);
    auto old=f.link.epoch;
    f.link.lost(200);
    assert(!f.feed(ack) && f.link.tick(1200));
    f.start();
    assert(!f.rx.receive(old,{ack.data(),ack.size()},100));
    assert(f.feed(ack) && f.feed({0,8,0,11,8,3,16,3,24,3,32,4}));
    assert(f.gestures.size()==2 && f.rx.stats.ignored==1);
}
static void adverse() {
    for(auto mutation:{3,9,11,15,17,19}) {
        Fixture f;
        f.start();
        auto reply=ack;
        reply[mutation]=0;
        f.feed(reply);
        assert(!f.link.ready());
    }
    for(auto invalid:std::vector<Buffer>{
            {4,0,0,1}, {0x80,3,0,1,2,0,1}, {0x80,4,0,1,128,0,0,1},
            {0x80,4,0,5,3,0,192,1}, {0,4,0x1c,5,8,3,16,0},
            {0x80,8,0,10,2,0,2,13,8,1,8,2},
            {0x80,8,0,10,2,0,2,13,8,1,16,128},
            {0x80,10,0,10,2,0,2,15,8,1,16,2,26,255}}) {
        Fixture f;
        f.start();
        assert(f.feed(ack));
        append(invalid,tap);
        assert(!f.feed(invalid) && f.link.stage==Stage::Blocked);
        assert(!f.feed(ack) && f.gestures.empty());
    }
    Fixture f;
    f.start(UINT32_MAX-1);
    assert(f.rx.poll(f.link.epoch,2997));
    assert(!f.rx.poll(f.link.epoch,2998) && f.link.stage==Stage::Retry);
    f.start();
    assert(f.feed(ack) && f.feed({0x80,16}));
    assert(!f.feed(tap,1100) && f.link.stage==Stage::Retry);
    f.start();
    for(unsigned i=0;i<16;i++) assert(f.feed({0x80,4,0,uint8_t(i),1,0,0,1}));
    assert(!f.feed({0x80,4,0,16,1,0,0,1}));
}
static void sensors() {
    Fixture f;
    f.start(0,{2048,8,16,16,0});
    assert(f.feed(ack) && f.feed(tap));
    assert(f.feed({0,8,0,11,8,2,16,2,24,2,40,1},220)); // same action, derived
    assert(f.feed({0,10,0,11,8,3,16,3,24,2,32,3,96,1},230)); // synthetic
    assert(f.feed({0,8,0,11,8,4,16,4,24,1,40,7},300));
    assert((f.gestures==std::vector<Gesture>{Gesture::Index,Gesture::Left}));
    assert(f.rx.stats.duplicates==1 && f.rx.stats.ignored==1);
    assert(f.feed({0x80,16,0,12,2,0,2,15,8,1,16,5,26,6,255,255,0,128,1,2},310));
    Buffer q={0x80,26,0,13,2,0,2,18,8,1,16,5,26,16,0,0,128,63};
    q.resize(30);
    assert(f.feed(q,320) && f.gyroCount==1 && f.orientationCount==1);
    Buffer raw={0x81,11,0,14,2,0,2,10,8,1,16,1,26,128,2,255,254};
    raw.resize(271);
    assert(f.feed(raw,330));
    raw[9]=3; raw[11]=3;
    assert(f.feed(raw,340) && f.batches==2 && f.rx.stats.emgGaps==1);
    Buffer battery={0x80,16,0,8,2,0,3,0x15,8,1,16,1,26,6,10,4,8,83,16,0};
    assert(f.feed(battery,350) && f.link.battery<0);
    assert(f.rx.queryBattery(f.link.epoch).size==16);
    assert(f.feed(battery,360) && f.link.battery==83);
    assert(!f.rx.queryBattery(f.link.epoch).size);
    auto wrong=tap;
    wrong[3]=8;
    assert(f.feed(wrong,365) && f.gestures.size()==2);
    q[17]=127; // +infinity
    assert(!f.feed(q,370) && !f.link.ready());
    f.start();
    assert(f.feed(ack) && f.feed(raw) && f.batches==2);
}
struct Output: Sink {
    unsigned sent=0;
    bool send(const Report &) override { ++sent; return true; }
};
static void integration() {
    Output out;
    Controller c(out);
    VirtualBand mock(c);
    c.host(7); c.setMode(Mode::Gesture);
    assert(!mock.connect(0,false) && !c.arm(0));
    assert(mock.connect(10) && !c.armed() && c.arm(20));
    for(unsigned i=0;i<9;i++) assert(mock.input(i,300+i*300));
    assert(out.sent==18 && mock.stream.stats.frames==10);
    assert(!mock.input(0,3000,250));
    c.band.lost(3100); c.tick(4100);
    assert(mock.connect(4100) && !c.armed() && !mock.input(0,4200));
    uint16_t adc[64*128]{};
    adc[120]=5;
    Features features;
    assert(!mock.samples(adc,-1,4250,features));
    for(unsigned i=0;i<64;i++) {
        auto p=fixture::quiet(i);
        if(i>=16 && i<32) for(unsigned j=0;j<128;j+=8) p.adc[j]+=fixture::noise(i*128+j+60000,200);
        std::copy(p.adc.begin(),p.adc.end(),adc+i*128);
    }
    assert(mock.samples(adc,-1,4300,features));
    assert(!mock.samples(adc,31,4400,features) && mock.stream.stats.emgGaps==1);
    assert(out.sent==18);
}
int main() {
    for(unsigned i=0;i<256;i++) {
        uint8_t p[]={uint8_t(i),0};
        assert(band_psm(p,2)==(i>=128 ? i : 0) && !band_psm(p,1));
        p[1]=1;
        assert(!band_psm(p,2));
    }
    assert(bandSelfTest());
    framing(); adverse(); sensors(); integration();
    std::puts("PASS  PSM / DataX / subscription / gestures / EMG / IMU / battery / stale sessions");
}
