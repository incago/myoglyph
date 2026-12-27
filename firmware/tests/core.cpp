#include "input_controller/controller.hpp"
#include "inference_engine/cnn.hpp"
#include "power_manager/policy.hpp"
#include "device_config/usb.hpp"
#include "diagnostics/counters.hpp"
#include "neural_band/emg_frame.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace bridge;
struct Mock : Sink {
    std::vector<Report> trace;
    int fail=0;
    bool send(const Report &r) override { trace.push_back(r); return int(trace.size())!=fail; }
};
void connect(BandLink &b) {
    b.scan(); assert(b.found()); assert(b.select(true)); assert(b.connected(b.epoch));
    assert(b.authenticated(b.epoch,true) && !b.ready());
    assert(b.subscribed(b.epoch,0));
}
void safety() {
    Mock hid;
    Controller c(hid);
    assert(!c.arm(0));
    connect(c.band);
    auto e=c.band.epoch;
    c.host(7);
    for(auto m:{Mode::Training,Mode::Debug,Mode::Standby}) {
        c.setMode(m);
        assert(!c.arm(0) && !c.event(e,0,0,0) && !c.write(U'ㄱ',e,0,true) && !c.testKey(U'ㄴ',0));
    }
    c.setMode(Mode::Gesture); assert(c.arm(10));
    assert(!c.event(e,0,9,10) && !c.event(e,0,10,211));
    assert(c.event(e,0,250,251) && !c.event(e,1,251,252));
    assert(hid.trace.size()==2 && hid.trace[0].data[2]==44 && hid.trace[1].data[2]==0);
    assert(c.mapping.assign(0,"vol+") && !c.mapping.assign(45,"enter") && !c.mapping.assign(0,"sudo"));
    assert(c.event(e,0,350,350) && hid.trace[2].id==3 && hid.trace[2].data[0]==0xe9);
    assert(c.event(e,9,500,501) && hid.trace[4].id==2 && hid.trace[4].data[0]==1);
    c.host(0); c.host(1);
    assert(!c.armed() && c.arm(600) && !c.event(e,0,600,600));
    c.band.lost(700); c.tick(701); assert(!c.armed());
    connect(c.band); assert(c.arm(750) && !c.event(e,1,760,761));
    c.tick(30750); assert(!c.armed());
    c.setMode(Mode::Writing); assert(c.arm(31000));
    assert(!c.write(U'ㅘ',c.band.epoch,31001,false));
    assert(c.write(U'ㅘ',c.band.epoch,31002,true) && hid.trace.size()==10);
    c.setMode(Mode::KeyTest); assert(c.arm(32000));
    hid.fail=12; assert(!c.testKey(U'ㄱ',32001) && !c.armed() && c.errors==1);
    c.host(7); assert(c.arm(32500)); assert(c.testAction(10,32501));
    assert(!c.armed() && hid.trace[12].id==2);
    assert(c.arm(33000)); hid.fail=15;
    assert(!c.testKey(U'ㄱ',33001) && !c.armed() && hid.trace.size()==16);
}
void routing() {
    constexpr int usage[]={10,14,22,21,16,9};
    for(int i=0;i<6;i++) assert(encode(U"ㅎㅏㄴㄱㅡㄹ"[i]).first.data[2]==usage[i]);
    for(auto s:symbols) assert(encode(s).first.id==1);
    for(auto s:compounds) assert(encode(s).second.id==1);
    assert(encode(U'ㄲ').first.data[0]==2 && encode(U'한').first.id==0);
    assert(encode(U'?').first.data[2]==56 && encode(U'\b').first.data[2]==42);
    assert(mouse(-8,7,-1).data[3]==255);
    assert(key(44,1).data[0]==1);
    BatterySchedule battery;
    assert(battery.due(0,false,false));
    assert(!battery.due(9999,false,false));
    assert(battery.due(10000,false,false));
    assert(!battery.due(69999,true,false));
    assert(battery.due(70000,true,false));
    assert(battery.due(70001,true,true)); // connection while dark
    assert(battery.due(130001,true,false));
    assert(battery.due(130002,false,false)); // wake
    assert(battery.due(UINT32_MAX-2000,false,false));
    assert(!battery.due(7998,false,false));
    assert(battery.due(7999,false,false));
    Backlight active;
    active.update(60000,false,true);
    assert(active.brightness()==65);
    active.update(74999,false,false);
    assert(active.brightness()==65);
    active.update(75000,false,false);
    assert(active.brightness()==20);
    assert(!active.update(75001,true,false) && active.brightness()==65);
    active.update(105001,false,false);
    assert(active.brightness()==0);
    active.update(105002,false,true);
    assert(active.brightness()==65);
    usb::Permission permission;
    permission.update(10,false,true,true);
    assert(!permission.open);
    permission.update(UINT32_MAX-99,true,true,true);
    permission.update(59899,true,true,false);
    assert(permission.open);
    permission.update(59900,true,true,false);
    assert(!permission.open);
    permission.update(60000,true,true,true);
    permission.update(60001,true,false,false);
    assert(!permission.open);
    permission.update(60002,true,true,true);
    permission.update(60003,false,true,false);
    assert(!permission.open);
    Backlight custom;
    custom.level=120; custom.seconds=15;
    assert(custom.brightness()==120);
    custom.update(7500,false,false);
    assert(custom.brightness()==20);
    custom.update(15000,false,false);
    assert(custom.brightness()==0);
    Backlight light;
    assert(!light.update(30000,false,false) && light.asleep);
    assert(light.update(30100,true,false) && !light.asleep);
}
void retries() {
    BandLink b;
    assert(!b.connected(0)); b.scan(); assert(b.found() && !b.select(false));
    b.lost(10); assert(!b.tick(60000));
    b.stop(); b.scan(); assert(b.found() && b.select(true) && b.connected(b.epoch));
    assert(!b.authenticated(b.epoch,false) && b.stage==Stage::Blocked);
    b.stop(); connect(b); uint32_t now=UINT32_MAX-5;
    for(int i=0;i<5;i++) {
        auto old=b.epoch;
        b.lost(now); now+=1000u<<i;
        assert(!b.tick(now-1) && b.tick(now) && b.found() && b.select(true));
        assert(!b.connected(old));
    }
    b.lost(now); assert(b.stage==Stage::Blocked);
}
void frames() {
    Format fmt{2048,8,16,16,0};
    uint8_t bytes[265]={8,1,16,2,26,128,2,0x34,0x12};
    Packet p{};
    assert(decodeBatch(fmt,bytes,263,p) && p.seq==1 && p.us==2 && p.adc[0]==0x1234);
    for(size_t len=0;len<263;len++) assert(!decodeBatch(fmt,bytes,len,p));
    bytes[263]=8;
    assert(!decodeBatch(fmt,bytes,sizeof bytes,p));
    bytes[1]=0x80;
    assert(!decodeBatch(fmt,bytes,263,p));
    bytes[1]=1; bytes[6]=3;
    assert(!decodeBatch(fmt,bytes,263,p));
    assert(!decodeBatch(fmt,nullptr,263,p));
}
void signal() {
    Window w; Packet p{}; Features f{};
    w.start({1000,8,16,16,0}); assert(!w.push(p));
    for(int bad=0;bad<6;bad++) {
        w.start({2048,8,16,16,0});
        for(int i=0;i<64;i++) {
            p.seq=i; p.us=i*7812;
            if(i==30 && bad==1) p.seq++;
            if(i==30 && bad==2) p.us-=2000;
            if(i==30 && bad==3) p.seq--;
            if(i==30 && bad==4) break;
            p.adc[0]=bad==5?0:65535;
            if(!w.push(p)) break;
        }
        assert(w.finish(f)==(bad==0));
    }
    Weights weights{}; Cnn cnn(weights); assert(cnn.predict(f).id==-1);
    // The runner-up can refine review only after the model accepts a winner.
    f.fill(1);
    weights.labels=3;
    weights.ids[0]=3; weights.ids[1]=5; weights.ids[2]=7;
    weights.conv[1]=1;
    weights.dense[0]=8; weights.dense[96]=10; weights.dense[192]=9;
    auto guess=cnn.predict(f);
    assert(guess.id==5 && guess.runner==7 && guess.gap==10);
    weights.minGap=11;
    assert(cnn.predict(f).id==-1 && cnn.predict(f).runner==-1);
    weights.minGap=0;
    weights.dense[192]=10;
    assert(cnn.predict(f).id==-1 && cnn.predict(f).runner==-1);
    Measure t; t.record(11); t.record(1); assert(t.mean()==6 && t.worst==11);
}
int main() {
    safety(); routing(); retries(); frames(); signal();
    puts("PASS  controller / HID / Korean / power / retry / EMG");
}
