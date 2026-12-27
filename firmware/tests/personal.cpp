#include "inference_engine/handwriting.hpp"
#include "inference_engine/personal.hpp"
#include "diagnostics/stroke_fixture.hpp"
#include "virtual_band.hpp"
#include "inference_engine/latin.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#include <fstream>
#include "diagnostics/personal_check.hpp"
using namespace bridge;
using namespace bridge::models;

struct Memory {
    std::vector<uint8_t> slots[2];
    bool fail=false;
    void select(unsigned mode) { assert(mode==3); }
    Read read(unsigned i,uint8_t* data,unsigned& n) {
        n=slots[i].size();
        if(!n) return Read::Empty;
        std::memcpy(data,slots[i].data(),n);
        return Read::Data;
    }
    bool write(unsigned i,const uint8_t* data,unsigned n) {
        if(fail) return false;
        slots[i].assign(data,data+n);
        return true;
    }
    void install(unsigned kind) {
        // Single positive filter over all eight channels. Kinds 0/1 choose
        // opposite labels, 2 has no activation, 3 ties with valid activity.
        uint8_t bytes[10+288+192]={'G','5','S','1',0,1,0,2,0,1};
        if(kind!=2) for(unsigned i=0;i<8;i++) bytes[10+3*i+1]=1;
        if(kind<2) std::memset(bytes+298+kind*96,1,8);
        Bank bank(true,true);
        assert(bank.install(*this,bytes,sizeof(bytes),FormatCheck{})==Update::Installed);
    }
};
struct Block:Sink {
    bool send(const Report&) override { assert(false); return false; }
};

static void stream() {
    Memory memory;
    memory.install(0);
    memory.install(2);
    Personal<Memory> model(memory,3);
    assert(!model.startStrokes(false));
    Block sink;
    Controller ctl(sink);
    Handwriting writer(ctl,model);
    VirtualBand band(ctl,&writer);
    ctl.host(1);
    ctl.setMode(Mode::Writing);
    assert(band.connect(0) && ctl.arm(0));
    assert(writer.begin(fixture::format,0,emg::Alignment::nominal(),emg::Cadence::Standard,nullptr,nullptr,false,true));
    assert(ctl.selectLanguage(input::Selection::English,ctl.band.epoch,0));
    for(unsigned i=0;i<176;i++) {
        auto p=i<80?fixture::quiet(i):fixture::stroke(i,0,i-80,48,124);
        auto now=uint32_t(p.us/1000);
        assert(writer.receiving(ctl.band.epoch,now) && band.packet(p,now));
        assert(!writer.pump(now).added);
    }
    assert(!writer.stats.classified && !model.strikes() && writer.stats.blocked==1);
    assert(ctl.selectLanguage(input::Selection::Korean,ctl.band.epoch,1370));
    assert(ctl.edit(U'ㄱ',ctl.band.epoch,1370));
    for(unsigned i=0;i<400 && writer.active();i++) {
        const unsigned j=i<80?0:(i-80)/96;
        auto p=i<80?fixture::quiet(i+176):fixture::stroke(i+176,j,(i-80)%96,48,123+j);
        uint32_t ms=p.us/1000;
        assert(writer.receiving(ctl.band.epoch,ms) && band.packet(p,ms));
        assert(!writer.pump(ms).added);
    }
    assert(writer.stats.classified==3 && !ctl.armed() && !writer.queued());
    assert(!ctl.draft().size() && !ctl.pending() && !ctl.sent);
    assert(model.slot()==0 && !std::memcmp(memory.slots[1].data(),"G5Q1",4));
    Personal<Memory> reboot(memory,3);
    assert(reboot.start() && reboot.slot()==0);
    Features x{};
    x[0]=127;
    assert(reboot.predict(x).id==0);
}

static void fixtureTest(const char* path) {
    std::ifstream input(path,std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(input)),{});
    Memory store;
    Bank bank(true,true);
    assert(bank.install(store,bytes.data(),bytes.size(),FormatCheck{})==Update::Installed);
    check::PersonalTrial<Memory> trial(store);
    auto play=[&](){
        auto status=trial.begin(0);
        for(unsigned now=0;now<6000 && trial.running;now+=10) status=trial.tick(now,true);
        puts(status);
        return status;
    };
    assert(!std::strcmp(play(),"G5S 6/6 OK"));
    std::fill(bytes.begin()+8+bytes[7],bytes.end(),0);
    assert(bank.install(store,bytes.data(),bytes.size(),FormatCheck{})==Update::Installed);
    assert(!std::strcmp(play(),"G5S recovered A"));
    assert(!std::strcmp(play(),"G5S 6/6 OK"));
}
static void englishStream(const char* path) {
    std::ifstream file(path,std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)),{});
    Latin model;
    assert(model.decode(bytes.data(),bytes.size(),true));
    Block sink;
    Controller ctl(sink);
    Handwriting writer(ctl,model);
    VirtualBand band(ctl,&writer);
    ctl.host(1);
    ctl.setMode(Mode::Writing);
    assert(band.connect(0) && ctl.arm(0));
    assert(ctl.selectLanguage(input::Selection::English,ctl.band.epoch,0));
    assert(writer.begin(fixture::format,0,emg::Alignment::nominal(),emg::Cadence::Standard,nullptr,nullptr,false,true));
    constexpr unsigned labels[]={0,28,42};
    for(unsigned i=0;i<80+3*96;i++) {
        const auto id=labels[i<80?0:(i-80)/96];
        auto p=i<80?fixture::quiet(i):fixture::english(i,id,(i-80)%96,48,900+id);
        auto now=uint32_t(p.us/1000);
        assert(writer.receiving(ctl.band.epoch,now) && band.packet(p,now));
        writer.pump(now);
    }
    assert(ctl.draft().preview().view()==U"a2@" && !ctl.sent && !ctl.pending());
}
int main(int argc,char** argv) {
    if(argc>=2) fixtureTest(argv[1]);
    if(argc>=3) englishStream(argv[2]);
    stream();
    for(unsigned kind:{1,2,3}) {
        Memory store;
        store.install(0);
        store.install(kind);
        Personal<Memory> model(store,3);
        assert(model.start());
        Prediction p;
        Features x{};
        x[0]=127;
        for(unsigned j=0;j<4;j++) {
            x[1]=j;
            assert(model.recognize(x,p));
            assert(model.strikes()==(kind==2 ? 1u:0u));
            // Reset each inactive example with a confirmed peer failure.
            if(kind==2) assert(model.evaluate(x,1,p)==Outcome::Normal);
        }
        for(int i=0;i<4;i++) assert(model.evaluate(x,0,p)==Outcome::Normal);
        assert(model.strikes()==1);
        x[1]=4;
        assert(model.evaluate(x,0,p)==Outcome::Normal);
        x[1]=5;
        if(kind==1) store.fail=true;
        if(kind==2) store.slots[0][8]^=1;
        if(kind==3) store.install(1);
        auto before=store.slots[1];
        assert(model.evaluate(x,0,p)==Outcome::Fault);
        assert(store.slots[1]==before && !model.recognize(x,p));
    }
    puts("PASS  live DataX rollback, locked draft, restart, ambiguity, stale and failed storage");
}
