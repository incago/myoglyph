// Synthetic G5E replay. Only features enter the classifier. No device or OS HID.
#include "inference_engine/latin.hpp"
#include "inference_engine/handwriting.hpp"
#include "diagnostics/stroke_fixture.hpp"
#include "virtual_band.hpp"
#include <cassert>
#include <fstream>
#include <iostream>
#include <vector>

using namespace bridge;
using namespace bridge::input;

struct Phone final: Sink {
    std::vector<Report> reports;
    bool send(const Report& r) override { reports.push_back(r); return true; }
};

// Also change language inside a detected stroke, before classification.
static void switchDuringStroke(const Latin& model) {
    Phone phone;
    Controller c(phone);
    Handwriting writer(c,model);
    VirtualBand band(c,&writer);
    c.host(1);
    c.setMode(Mode::Writing);
    assert(band.connect(0) && c.arm(0));
    const auto epoch=c.band.epoch;
    assert(c.selectLanguage(Selection::English,epoch,0));
    assert(writer.begin(fixture::format,0,emg::Alignment::nominal(),
                        emg::Cadence::Standard,nullptr,nullptr,false,true));
    unsigned starts=0;
    for(unsigned i=0;i<80+2*96;++i) {
        const auto p=i<80 ? fixture::quiet(i) : fixture::english(i,0,(i-80)%96,48,900);
        const auto now=uint32_t(p.us/1000);
        assert(writer.receiving(epoch,now) && band.packet(p,now));
        const auto result=writer.pump(now);
        if(result.event==emg::Event::Start && ++starts==1) {
            assert(c.selectLanguage(Selection::Korean,epoch,now));
            assert(c.selectLanguage(Selection::English,epoch,now));
        }
        if(starts==1) assert(!c.draft().size() && !writer.stats.classified);
    }
    assert(starts==2 && writer.stats.blocked==1 && writer.stats.classified==1);
    assert(c.draft().preview().view()==U"a" && !c.pending() && phone.reports.empty());
}

// One independent replay per sample. Keep an existing draft during the negative
// checks so that clearing, replacing and appending are all observable.
static void replay(const Latin& model,const Features& x,bool confirmEnglish) {
    Phone phone;
    Controller c(phone);
    VirtualBand band(c);
    c.host(1);
    c.setMode(Mode::Writing);
    assert(band.connect(0) && c.arm(0));
    const auto epoch=c.band.epoch;
    const auto en=model.language();
    assert(c.edit(U'한',epoch,1));
    const auto before=c.draft().preview();
    const auto ko=c.beginCapture(epoch,2,Language::Korean);
    assert(c.currentCapture(ko));
    const auto id=model.predict(x,true).id;
    const bool misrouted=c.review(ko,en,id,100,101);
    assert(!misrouted && c.draft().preview().view()==before.view());
    const auto denied=c.beginCapture(epoch,102,en);
    assert(!c.currentCapture(denied) && !c.review(denied,en,id,103,104));

    // A round trip to the original language must not restore an old result.
    assert(c.selectLanguage(Selection::English,epoch,105));
    const auto old=c.beginCapture(epoch,106,en);
    assert(c.currentCapture(old));
    assert(c.selectLanguage(Selection::Korean,epoch,107));
    assert(c.selectLanguage(Selection::English,epoch,108));
    const auto fresh=c.beginCapture(epoch,109,en);
    const bool stale=c.review(old,en,id,110,111);
    assert(!stale && c.currentCapture(fresh) && c.draft().preview().view()==before.view());
    assert(!c.pending() && !c.sendNext(112) && phone.reports.empty());

    // The language selection cannot identify the wearer's intended script.
    c.cancel();
    assert(c.selectLanguage(Selection::English,epoch,113));
    const auto ticket=c.beginCapture(epoch,114,en);
    const bool added=c.review(ticket,en,id,200,201);
    assert(added==(id>=0) && !c.review(ticket,en,id,201,202));
    const auto text=c.draft().preview();
    assert(text.size==unsigned(added));
    if(added) assert(text.data[0]==alphabet(en)[id]);
    assert(!c.pending() && !c.sendNext(203));
    const auto unconfirmed=phone.reports.size();
    assert(!unconfirmed);
    assert(!c.confirmMixed(epoch,204,Language::Unknown,Switch::Manual));
    assert(!c.pending() && !c.sendNext(205) && phone.reports.empty());

    // Only the separate English control set is ever confirmed.
    if(confirmEnglish) {
        assert(added && c.confirmMixed(epoch,206,Language::Korean,Switch::Manual));
        const auto ch=text.data[0];
        if(latin(ch)) {
            assert(!c.sendNext(206) && c.requested()==en);
            assert(!c.acknowledge(Language::Korean,epoch,236));
            assert(!c.sendNext(237) && phone.reports.empty());
            assert(c.acknowledge(en,epoch,238));
        }
        assert(c.sendNext(238) && !c.pending() && !c.draft().size());
        assert(phone.reports.size()==2 && phone.reports[0].id==1 &&
               phone.reports[0].data==stroke(ch).data && phone.reports[1].data==key(0).data);
    }
    std::cout<<id<<' '<<misrouted<<' '<<stale<<' '<<added<<' '<<unconfirmed<<' '
             <<phone.reports.size()<<'\n';
}

int main(int argc,char** argv) {
    if(argc!=3) return 2;
    const std::string_view mode=argv[2];
    if(mode!="unconfirmed" && mode!="english-control") return 2;
    std::ifstream file(argv[1],std::ios::binary);
    uint8_t data[Latin::limit+1];
    file.read(reinterpret_cast<char*>(data),sizeof(data));
    Latin model;
    if(!model.decode(data,unsigned(file.gcount()),true)) return 2;
    if(mode=="english-control") switchDuringStroke(model);
    while(std::cin>>std::ws && !std::cin.eof()) {
        Features x{};
        for(auto &v:x) {
            int n;
            if(!(std::cin>>n) || n<0 || n>127) return 2;
            v=int8_t(n);
        }
        replay(model,x,mode=="english-control");
    }
    return std::cin.eof()?0:2;
}
