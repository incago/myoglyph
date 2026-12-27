#include "input_controller/controller.hpp"
#include <cassert>
#include <cstdio>
#include <vector>

using namespace bridge;
using namespace bridge::hangul;

static Draft typed(std::u32string_view events) {
    Draft d;
    for(auto c:events) assert(d.input(c));
    return d;
}

static void check(std::u32string_view input,std::u32string_view expected,std::u32string_view keys={}) {
    auto draft=typed(input);
    assert(draft.preview().view()==expected);
    Text plan;
    assert(draft.plan(plan));
    if(!keys.empty()) assert(plan.view()==keys);
    assert(typed(plan.view()).preview().view()==expected);
    for(auto key:plan.view()) assert(encode(key).first.id==1 && !encode(key).second.id);
}

static void syllables() {
    for(char32_t c=U'가';c<=U'힣';c++) {
        const Keys k(c);
        assert(k.size>=2 && k.size<=5);
        check({&c,1},{&c,1},{k.data,k.size});
    }
    check(U"ㅎㅏㄴㄱㅡㄹ",U"한글");
    check(U"ㅇㅏㄴㄴㅕㅇㅎㅏㅅㅓㅣㅇㅛ!",U"안녕하세요!",U"ㅇㅏㄴㄴㅕㅇㅎㅏㅅㅔㅇㅛ!");
    check(U"ㅎㅏㄴㄱㅡㄹㅇㅣ ㅈㅗㅎㅇㅏ!",U"한글이 좋아!");
    check(U"ㅎㅏㄱㄱㅛ",U"학교",U"ㅎㅏㄱㄱㅛ");
    check(U"ㅇㅏㄲㅏ",U"아까");
    check(U"ㅇㅏㄱㄱㅏ",U"악가");
    check(U"ㅇㅏ|ㄱㄱㅏ",U"아까",U"ㅇㅏㄲㅏ");
    check(U"ㅇㅏㅆㅓ",U"아써");
    check(U"ㅇㅏㅅㅅㅓ",U"앗서");
    check(U"ㄱㄱㅗㅊ",U"꽃",U"ㄲㅗㅊ");
    check(U"ㄷㄷㅏ ㅂㅂㅓ ㅅㅅㅣ ㅈㅈㅏ",U"따 뻐 씨 짜");
    check(U"ㅇㅜㅓㅣ ㅇㅗㅏㅣ ㅇㅑㅣ ㅇㅕㅣ",U"웨 왜 얘 예",U"ㅇㅜㅔ ㅇㅗㅐ ㅇㅒ ㅇㅖ");
    check(U"ㄱㅏㅂㅅㅣ",U"갑시");
    check(U"ㄱㅏㅄㅇㅣ",U"값이");
    check(U"읽어 봐.\n괜찮아?",U"읽어 봐.\n괜찮아?");
    check(U"ㄷㅏㄹㄱㅏ",U"달가");
    check(U"ㄱㅏㄸㅏ",U"가따");
    check(U"ㅏㄴ",U"ㅏㄴ");
    check(U"ㄱ, ㅂ!",U"ㄱ, ㅂ!");
    check(U"ㅊㅗㅣ",U"최");
    check(U"ㄱㅏㄴㅏㄷㅏ",U"가나다");
}

static void edits() {
    auto d=typed(U"ㄱㅗㅏㅣㄴ");
    for(auto expected:{U"괘",U"과",U"고",U"ㄱ",U""}) {
        assert(d.erase() && d.preview().view()==expected);
    }
    assert(!d.erase() && !d.input(U'|') && !d.input(U'A') && !d.input(U'🙂'));
    d=typed(U"ㄷㅏㄹㄱㅏ");
    assert(d.erase() && d.preview().view()==U"닭");
    assert(d.input(U'ㅏ') && d.erase(true) && d.preview().view()==U"달");
    d=typed(U"학교");
    assert(d.erase(true) && d.preview().view()==U"학");
    assert(d.input(U'\b') && d.preview().view()==U"하");
    d=typed(U"ㄱ|ㅏ");
    Text plan;
    assert(!d.plan(plan) && !plan.size);
    assert(d.erase() && d.boundary() && !d.input(U'|'));
    assert(d.erase() && d.input(U'ㅏ') && d.plan(plan));
    char text[4]; d.preview().utf8(text);
    assert(std::string_view(text)=="가");
    char small[3]; d.preview().utf8(small); assert(!small[0]);
    d.clear();
    for(size_t i=0;i<Text::limit-1;i++) assert(d.input(U'.'));
    assert(!d.input(U'과') && d.size()==Text::limit-1);
    assert(d.input(U'!') && !d.input(U'!') && d.plan(plan));
    assert(plan.size==Text::limit);
}

struct Recorder final: Sink {
    std::vector<Report> reports;
    size_t failAt=0;
    bool send(const Report &r) override {
        reports.push_back(r);
        return reports.size()!=failAt;
    }
};
static void connect(BandLink &b) {
    b.scan();
    assert(b.found() && b.select(true) && b.connected(b.epoch));
    assert(b.authenticated(b.epoch,true) && b.subscribed(b.epoch,0));
}
static void transmission() {
    Recorder out;
    Controller c(out);
    connect(c.band);
    auto id=c.band.epoch;
    c.setMode(Mode::Writing); c.host(2);
    assert(!c.arm(0));
    c.host(1);
    assert(!c.edit(U'한',id,0) && c.arm(0));
    assert(!c.edit(U'한',id-1,0) && !c.confirm(id,0));
    assert(c.edit(U'한',id,0) && c.edit(U'글',id,0));
    assert(out.reports.empty() && !c.write(U'ㄱ',id,0,true));
    assert(c.confirm(id,10) && c.pending()==6);
    assert(!c.confirm(id,10) && !c.edit(U'!',id,10) && !c.eraseGlyph(id,10));
    unsigned now=10;
    for(int usage:{10,14,22,21,16,9}) {
        assert(c.sendNext(now) && !c.sendNext(now+29));
        assert(out.reports[out.reports.size()-2].data[2]==usage);
        assert(out.reports.back().data[2]==0);
        now+=30;
    }
    assert(!c.draft().size() && !c.pending() && !c.sendNext(now));
    assert(c.sent==6 && out.reports.size()==12);
    assert(c.edit(U'왜',id,200) && c.confirm(id,200));
    c.cancel();
    assert(!c.sendNext(200) && c.armed());
    assert(c.edit(U'왜',id,300) && c.confirm(id,300) && c.sendNext(300));
    c.band.lost(310);
    assert(!c.sendNext(330) && !c.pending() && !c.armed());
    connect(c.band);
    assert(c.arm(350) && !c.sendNext(350) && !c.edit(U'한',id,350));
    id=c.band.epoch;
    assert(c.edit(U'한',id,350) && c.confirm(id,350));
    c.host(0); c.host(1);
    assert(!c.sendNext(380) && !c.draft().size());
    assert(c.arm(400) && c.edit(U'간',id,400) && c.confirm(id,400));
    c.setMode(Mode::Training);
    assert(!c.sendNext(430) && !c.edit(U'한',id,430));
    c.setMode(Mode::Writing);
    assert(c.arm(500) && c.edit(U'한',id,500) && c.confirm(id,500));
    assert(!c.sendNext(30500) && !c.pending() && !c.armed());
    now=UINT32_MAX-9;
    assert(c.arm(now) && c.edit(U'까',id,now) && c.confirm(id,now));
    assert(c.sendNext(now) && !c.sendNext(19) && out.reports[out.reports.size()-2].data[0]==2);
    out.failAt=out.reports.size()+2;
    assert(!c.sendNext(20) && !c.pending() && !c.armed() && c.errors==1);
    assert(c.arm(50) && !c.sendNext(50));
    assert(c.edit(U'한',id,30000) && !c.confirm(id,30000) && !c.pending());
    assert(c.draft().size()==3);
    c.tick(30050);
    assert(!c.draft().size() && !c.armed());
}
static void mixed() {
    using namespace bridge::input;
    Recorder sink;
    Controller c(sink);
    connect(c.band);
    const auto id=c.band.epoch;
    c.setMode(Mode::Writing);
    c.host(1);
    assert(c.arm(0));
    auto late=c.beginCapture(id,1,Language::Korean);
    assert(c.event(id,size_t(Gesture::Hold),2,2));
    assert(!c.event(id,size_t(Gesture::Hold),3,3));
    assert(!c.review(late,Language::Korean,0,3,3) && !c.edit(U'한',id,3));
    assert(!c.review(c.beginCapture(id,4,Language::Korean),Language::Korean,0,4,4));
    auto token=c.beginCapture(id,4,Language::English);
    assert(!c.review(token,Language::Korean,0,4,4));
    assert(!c.review(token,Language::English,0,4,4)); // Mismatch consumes this token.
    assert(c.review(c.beginCapture(id,5,Language::English),Language::English,25,5,5));
    assert(!c.review(c.beginCapture(id,6,Language::English),Language::English,46,6,6));
    assert(c.draft().preview().view()==U"z" && c.eraseGlyph(id,7));
    assert(c.selectLanguage(Selection::Korean,id,8));
    assert(c.edit(U'한',id,9));
    assert(c.selectLanguage(Selection::EnglishWord,id,10));
    for(auto ch:std::u32string_view(U"Ab2 ")) assert(c.edit(ch,id,11));
    assert(c.selection()==Selection::Korean && c.edit(U'글',id,12));
    assert(c.draft().preview().view()==U"한Ab2 글");
    assert(!c.replaceDraft(U"한Ab2 글",U"한글",c.interval(),id,13));
    assert(!c.confirm(id,14) && !c.confirmMixed(id,14,Language::Unknown,Switch::Manual));
    assert(c.confirmMixed(id,15,Language::Korean,Switch::ControlSpace));
    assert(sink.reports.empty() && c.pending()==10);
    for(unsigned t:{15,45,75,105}) assert(c.sendNext(t));
    assert(sink.reports.size()==8 && sink.reports[6].data[0]==1 && sink.reports[6].data[2]==44);
    assert(c.requested()==Language::English && c.hostLanguage()==Language::Unknown);
    assert(!c.selectLanguage(Selection::English,id,110));
    assert(!c.acknowledge(Language::English,id,112));
    assert(!c.acknowledge(Language::Korean,id,150));
    assert(!c.acknowledge(Language::English,id-1,151));
    assert(!c.sendNext(501) && c.armed() && sink.reports.size()==8);
    assert(c.acknowledge(Language::English,id,510));
    for(unsigned t:{510,540,570,600,630}) assert(c.sendNext(t));
    assert(sink.reports[8].data[0]==2 && sink.reports[8].data[2]==4);
    assert(sink.reports[10].data[2]==5 && sink.reports[12].data[2]==31);
    assert(c.requested()==Language::Korean && c.acknowledge(Language::Korean,id,660));
    for(unsigned t:{660,690,720}) assert(c.sendNext(t));
    assert(!c.pending() && !c.draft().size() && sink.reports.size()==24);
    for(unsigned i=1;i<sink.reports.size();i+=2)
        for(auto b:sink.reports[i].data) assert(!b);
    assert(c.selectLanguage(Selection::English,id,730));
    assert(c.edit(U'X',id,731) && c.confirmMixed(id,732,Language::Korean,Switch::Manual));
    assert(!c.sendNext(732) && sink.reports.size()==24);
    c.host(0);
    assert(!c.armed() && !c.pending() && !c.acknowledge(Language::English,id,800));
    c.host(1);
    assert(c.arm(810) && c.edit(U'나',id,811));
    assert(c.confirmMixed(id,812,Language::English,Switch::Lang1));
    assert(c.sendNext(812) && sink.reports[24].data[2]==0x90);
    c.tick(30810);
    assert(!c.armed() && !c.pending() && !c.draft().size());
    assert(c.arm(31000) && c.edit(U'가',id,31001));
    assert(c.confirmMixed(id,31002,Language::English,Switch::ControlSpace));
    sink.failAt=sink.reports.size()+2;
    assert(!c.sendNext(31002) && !c.armed() && !c.pending());
    for(unsigned i=0;i<26;i++) {
        assert(ascii(U'a'+i).data[2]==4+i && ascii(U'A'+i).data[0]==2);
        assert(ascii(U'A'+i).data[2]==4+i && !ascii(U'a'+i).data[0]);
    }
    for(unsigned i=0;i<10;i++) assert(ascii(U'0'+i).data[2]==(i?29+i:39));
    Draft d;
    assert(d.mixed(U'한') && d.mixed(U'X') && d.mixed(U'글'));
    assert(d.erase(true) && d.preview().view()==U"한X");
    assert(d.erase(true) && d.preview().view()==U"한" && !d.mixed(U'あ'));
}
int main() {
    syllables(); edits(); transmission(); mixed();
    std::puts("PASS  11,172 Hangul syllables / composition / KO+EN / correction / paced HID / interruption");
}
