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
// Exercise the same session and controller as the simulator. No radio sink.
struct Pipeline final: Sink, Listener {
    std::vector<Report> reports;
    unsigned failAt=0, samples=0;
    Controller ctl{*this};
    BandLink &link=ctl.band;
    InputSession session{ctl,*this};
    Pipeline() { ctl.host(7); ctl.setMode(Mode::Gesture); }
    bool send(const Report &r) override {
        reports.push_back(r);
        return reports.size()!=failAt;
    }
    void emg(const Packet&) override { ++samples; }
    bool feed(const Buffer &b,uint32_t now) {
        return session.receive(link.epoch,{b.data(),b.size()},now);
    }
    void connect(uint32_t now) {
        if(link.stage!=Stage::Scanning) link.scan();
        assert(link.found() && link.select(true) && link.connected(link.epoch));
        assert(!session.begin(link.epoch,now).size && !feed(ack,now) && !ctl.arm(now));
    }
    void subscribe(uint32_t now) {
        connect(now);
        assert(link.authenticated(link.epoch,true));
        assert(session.begin(link.epoch,now,{2048,8,16,16,0}).size);
        assert(!ctl.arm(now) && feed(tap,now) && !session.queued());
    }
    void ready(uint32_t now=0) {
        subscribe(now);
        assert(feed(ack,now) && link.ready() && !ctl.armed());
        assert(ctl.arm(now));
    }
};
static Buffer button(uint8_t seq,uint8_t finger=2) {
    auto bytes=tap;
    bytes[9]=bytes[11]=seq;
    bytes[13]=finger;
    return bytes;
}
static void admission() {
    Pipeline p;
    p.connect(0);
    assert(!p.link.authenticated(p.link.epoch,false));
    assert(!p.feed(ack,1) && !p.ctl.arm(1) && p.link.stage==Stage::Blocked);
    p.subscribe(10);
    auto denied=ack;
    denied[11]=0;
    append(denied,tap);
    assert(!p.feed(denied,11) && !p.ctl.arm(11) && p.link.stage==Stage::Blocked);
    p.subscribe(20);
    assert(p.session.poll(p.link.epoch,3019));
    assert(!p.session.poll(p.link.epoch,3020) && p.link.stage==Stage::Retry);
    assert(p.link.tick(4020));
    p.ready(4020);
    const auto id=p.link.epoch;
    assert(p.feed(tap,4030) && p.session.queued()==1 && p.reports.empty());
    p.session.revoke(id);
    assert(!p.ctl.armed() && !p.session.queued() && p.link.stage==Stage::Blocked);
    assert(!p.session.pump(id,4040) && !p.feed(tap,4040) && !p.ctl.arm(4040));
    assert(!p.link.tick(90000) && p.reports.empty());
}
static void faults() {
    for(auto bad:std::vector<Buffer>{{4,0,0,1},{0x80,4,0,5,3,0,192,1}}) {
        Pipeline p;
        p.ready();
        Buffer combined=tap;
        append(combined,bad); // a valid prefix must not send before the error
        assert(!p.feed(combined,1) && p.link.stage==Stage::Blocked);
        assert(!p.session.queued() && !p.ctl.armed() && p.reports.empty());
    }
    // Crossing an arm boundary must never hide a subscription rejection.
    {
        Pipeline p;
        p.ready();
        assert(p.feed({0x80,4,0,5},1) && p.ctl.arm(1));
        assert(!p.feed({3,0,192,1},1) && !p.ctl.armed() && p.link.stage==Stage::Blocked);
    }
    Pipeline p;
    p.ready(UINT32_MAX-500);
    assert(p.feed(tap,UINT32_MAX-400) && p.feed({0x80,12},UINT32_MAX-399));
    auto id=p.link.epoch;
    assert(p.session.poll(id,599));
    assert(!p.session.poll(id,600) && p.link.stage==Stage::Retry);
    assert(!p.session.queued() && !p.ctl.armed() && p.reports.empty());
    assert(p.link.tick(1600));
    p.ready(1600);
    id=p.link.epoch;
    assert(p.feed(tap,1610) && p.feed(button(2,3),1710));
    p.failAt=2; // release fails while a second gesture is queued
    assert(!p.session.pump(id,1710) && !p.ctl.armed() && !p.session.queued());
    assert(p.ctl.errors==1 && !p.session.pump(id,1711) && p.reports.size()==2);
}
static void fifo() {
    Pipeline p;
    p.ready();
    auto id=p.link.epoch;
    for(unsigned i=1;i<=InputSession::capacity;i++) assert(p.feed(button(i),10));
    assert(p.session.queued()==InputSession::capacity && p.reports.empty());
    assert(!p.feed(button(InputSession::capacity+1),10));
    assert(p.session.overflows==1 && !p.session.queued() && !p.ctl.armed());
    assert(!p.session.pump(id,10) && p.reports.empty());
    assert(p.ctl.arm(10) && !p.session.pump(id,10));
    assert(p.feed(button(20),20) && p.feed(button(20),20));
    assert(p.feed(button(21,3),120) && p.session.queued()==2 && p.reports.empty());
    assert(p.session.pump(id,120) && p.session.pump(id,120));
    assert(p.reports.size()==4 && p.reports[0].data==key(44).data &&
           p.reports[2].data==key(42).data && p.reports[1].data==key(0).data &&
           p.reports[3].data==key(0).data);
    assert(p.feed(button(22),300) && !p.session.pump(id,501)); // over 200 ms old
    assert(p.feed(button(23),600));
    p.ctl.host(0);
    p.ctl.host(7);
    assert(!p.ctl.armed() && p.ctl.arm(600) && !p.session.pump(id,600));
    assert(p.feed(button(24),30599) && !p.session.pump(id,30600));
    assert(!p.ctl.armed() && !p.session.queued() && p.reports.size()==4);
}
static void boundaries() {
    for(size_t cut=1;cut<tap.size();++cut) {
        Pipeline p;
        p.ready();
        auto id=p.link.epoch;
        assert(p.session.receive(id,{tap.data(),cut},1));
        assert(p.ctl.stopIfArmed() && p.ctl.arm(1));
        Buffer rest(tap.begin()+cut,tap.end());
        append(rest,button(2,3));
        assert(p.feed(rest,1) && p.session.queued()==1);
        assert(p.session.pump(id,1) && p.reports.size()==2 && p.reports[0].data==key(42).data);
    }
    Pipeline p;
    p.ready();
    auto old=p.link.epoch;
    assert(p.feed(tap,10) && p.feed({0x80,12},11));
    p.session.lost(old,12);
    assert(!p.session.queued() && !p.ctl.armed() && p.link.tick(1012));
    p.subscribe(1012);
    assert(p.feed(ack,1013) && !p.ctl.armed() && p.feed(tap,1013));
    assert(!p.session.queued() && p.ctl.arm(1013));
    assert(p.feed(button(2),1014));
    p.session.lost(old,1015);
    p.session.revoke(old);
    assert(!p.session.receive(old,{tap.data(),tap.size()},1015) && !p.session.pump(old,1015));
    assert(p.link.ready() && p.ctl.armed() && p.session.queued()==1 && p.reports.empty());
    assert(p.session.pump(p.link.epoch,1015) && p.reports.size()==2);
}
static void writingLock() {
    Pipeline p;
    p.ctl.setMode(Mode::Writing);
    p.ready();
    const auto id=p.link.epoch;
    Buffer raw={0x81,11,0,14,2,0,2,10,8,1,16,1,26,128,2};
    raw.resize(271);
    assert(p.session.receive(id,{raw.data(),10},1) && p.ctl.arm(1));
    assert(p.session.receive(id,{raw.data()+10,raw.size()-10},1) && !p.samples);
    assert(p.feed(raw,1) && !p.samples); // replay of discarded sequence
    raw[9]=raw[11]=2;
    assert(p.feed(raw,1) && p.samples==1);
    assert(p.ctl.edit(U'한',id,2) && p.ctl.confirm(id,2) && p.ctl.pending()==3);
    p.session.revoke(id);
    assert(!p.ctl.draft().size() && !p.ctl.pending() && !p.ctl.armed());
    raw[9]=raw[11]=3;
    assert(!p.feed(raw,3) && p.samples==1 && !p.ctl.sendNext(3) && p.reports.empty());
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
    admission(); faults(); fifo(); boundaries(); writingLock();
    std::puts("PASS  DataX input queue / trust / overflow / stale arm and epoch / draft lock");
    std::puts("PASS  PSM / DataX / subscription / gestures / EMG / IMU / battery / stale sessions");
}
