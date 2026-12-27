// No radio, BLE adapter or OS keyboard is linked into this executable.
#include "virtual_band.hpp"
#include "weights.hpp"
namespace temporal {
#include "tcn.hpp"
}
#include <cassert>
#include <iostream>
#include <vector>
using namespace bridge;
static_assert(trained.synthetic && temporal::trained.synthetic);

struct Phone final: Sink {
    std::vector<Report> reports;
    int fail=-1;
    bool send(const Report& r) override {
        reports.push_back(r);
        return int(reports.size())!=fail;
    }
};
using Clip=std::array<uint16_t,8192>;
static std::array<Clip,24> clips;

template<class W>
void exercise(const W& weights) {
    Phone phone;
    Controller c(phone);
    VirtualBand band(c);
    Classifier engine(weights);
    c.host(7);
    c.setMode(Mode::Writing);
    uint32_t now=UINT32_MAX-2400; // cross the millisecond clock wrap mid-word
    assert(!band.connect(now,false) && !c.arm(now));
    assert(band.connect(now) && !c.armed());
    auto infer=[&](unsigned id,int missing=-1) {
        auto ticket=c.beginCapture(c.band.epoch,now,engine.language());
        Features f{};
        now+=500;
        bool ok=band.samples(clips[id].data(),missing,now,f);
        int prediction=ok?engine.predict(f).id:-1;
        if(missing<0) assert(prediction==int(id));
        else assert(!ok);
        bool added=c.review(ticket,engine.language(),prediction,now,now+2);
        assert(!c.review(ticket,engine.language(),prediction,now,now+3));
        now+=10;
        return added;
    };
    assert(!infer(13));
    assert(c.arm(now));
    for(auto ch:std::u32string_view(U"ㅎㅏㄴㄱㅡㄹ")) assert(infer(symbols.find(ch)));
    assert(c.draft().preview().view()==U"한글" && phone.reports.empty());
    assert(band.stream.stats.frames==1+7*64);
    assert(c.confirm(c.band.epoch,now) && c.pending()==6);
    // Independent USB usage expectations for G K S R M F.
    for(unsigned usage:{10,14,22,21,16,9}) {
        assert(c.sendNext(now));
        assert(!c.sendNext(now+29));
        auto &down=phone.reports[phone.reports.size()-2];
        auto &up=phone.reports.back();
        assert(down.id==1 && down.length==8 && down.data==key(usage).data);
        assert(up.id==1 && up.length==8 && up.data==key(0).data);
        now+=30;
    }
    assert(phone.reports.size()==12 && !c.pending() && !c.draft().size());
    for(int loss:{0,31,63}) assert(!infer(1,loss));
    assert(!c.confirm(c.band.epoch,now) && phone.reports.size()==12);
    for(unsigned i=0;i<24;i++) {
        assert(infer(i));
        assert(c.draft().preview().view()==symbols.substr(i,1));
        c.cancel();
    }
    assert(infer(0));
    auto token=c.beginCapture(c.band.epoch,now,engine.language());
    assert(c.edit(U'ㅏ',c.band.epoch,now));
    assert(!c.review(token,engine.language(),0,now,now));
    assert(c.confirm(c.band.epoch,now));
    assert(c.sendNext(now));
    c.band.lost(now);
    assert(!c.sendNext(now+30) && !c.armed() && !c.pending());
    now+=1100;
    assert(band.connect(now) && !c.armed() && !c.sendNext(now));
    assert(c.arm(now));
    token=c.beginCapture(c.band.epoch,now,engine.language());
    assert(c.arm(now));
    assert(!c.review(token,engine.language(),1,now,now));
    token=c.beginCapture(c.band.epoch,now,engine.language());
    assert(!c.review(token,engine.language(),1,now,now+201));
    now+=250;
    assert(infer(13) && c.confirm(c.band.epoch,now));
    phone.fail=int(phone.reports.size())+2;
    assert(!c.sendNext(now) && !c.armed() && !c.pending() && c.errors==1);
    assert(phone.reports.size()==16);
}
int main() {
    for(auto& clip:clips) for(auto& v:clip) if(!(std::cin>>v)) return 2;
    exercise(trained);
    exercise(temporal::trained);
    std::cout<<"PASS  DataX → EMG → CNN/TCN → 한글 → 12 virtual HID reports, stale, gap, drop, release failure\n";
}
