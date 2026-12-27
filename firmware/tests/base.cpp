#include "input_controller/controller.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
using namespace bridge;

struct Recorder final: Sink {
    std::vector<Report> attempts;
    size_t failAt=0;
    bool send(const Report& r) override {
        attempts.push_back(r);
        return attempts.size()!=failAt;
    }
    void checkPair(size_t offset,unsigned digit) const {
        assert(attempts.size()==offset+2);
        for(unsigned i=0;i<2;++i) {
            const auto &r=attempts[offset+i];
            std::array<uint8_t,8> bytes{};
            if(!i) bytes[2]=uint8_t(0x1e + digit - 1);
            assert(r.id==1 && r.length==8 && r.data==bytes);
        }
    }
};

static void restart(Controller& c, const Recorder& sink, uint32_t now) {
    const auto before=sink.attempts.size();
    assert(!c.armed() && !c.nextTestKey(now));
    assert(c.arm(now+1) && c.testSteps()==0 && sink.attempts.size()==before);
    assert(c.nextTestKey(now+2) && c.testSteps()==1);
    sink.checkPair(before,1);
}

static void sequence() {
    Recorder sink;
    Controller c(sink);
    assert(!c.armed() && !c.nextTestKey(0));
    c.setMode(Mode::KeyTest);
    assert(!c.arm(0));
    c.host(6); // Mouse and media only.
    assert(!c.arm(0) && !c.nextTestKey(0));
    c.host(1);
    assert(!c.nextTestKey(0) && c.arm(0));
    for(unsigned i=1;i<=6;++i) {
        assert(c.nextTestKey(i));
        sink.checkPair(2*(i-1),i);
        assert(c.testSteps()==i && c.armed()==(i<6));
    }
    assert(c.sent==6 && !c.errors && c.selection()==input::Selection::None);
    assert(!c.nextTestKey(7) && sink.attempts.size()==12);
    c.tick(30000);
    assert(c.testSteps()==6 && !c.armed());
    restart(c,sink,30001);
}

static void interruptions() {
    Recorder sink;
    Controller c(sink);
    c.host(1);
    c.setMode(Mode::KeyTest);
    restart(c,sink,0);
    assert(c.stopIfArmed() && !c.stopIfArmed()); // B stops before mode selection.
    assert(c.mode==Mode::KeyTest && c.testSteps()==0);
    restart(c,sink,10);
    c.host(0);
    assert(!c.armed() && !c.arm(14));
    c.host(1);
    restart(c,sink,20);
    c.setMode(Mode::Standby);
    assert(!c.nextTestKey(23));
    c.setMode(Mode::KeyTest);
    restart(c,sink,30);
    assert(sink.attempts.size()==8);
}

static void timeout(uint32_t start) {
    Recorder sink;
    Controller c(sink);
    c.host(1);
    c.setMode(Mode::KeyTest);
    assert(c.arm(start) && c.nextTestKey(start+29999u));
    sink.checkPair(0,1);
    // No intervening loop tick, and the first key must not renew the deadline.
    assert(!c.nextTestKey(start+30000u) && !c.armed() && sink.attempts.size()==2);
    restart(c,sink,start+30001u);
}

static void failures() {
    for(unsigned failure=1;failure<=12;++failure) {
        Recorder sink;
        sink.failAt=failure;
        Controller c(sink);
        c.host(1);
        c.setMode(Mode::KeyTest);
        assert(c.arm(0));
        const unsigned digit=(failure+1)/2;
        for(unsigned i=1;i<digit;++i) assert(c.nextTestKey(i));
        assert(!c.nextTestKey(digit));
        // The sink sees a release attempt even if the press failed.
        sink.checkPair(2*(digit-1),digit);
        assert(c.sent==digit-1 && c.errors==1 && c.testSteps()==0);
        restart(c,sink,10);
    }
}

int main() {
    static_assert(input::alphabet(input::Language::Korean).empty());
    assert(!encode(U'ㄱ').first.id);
    input::Editor editor;
    assert(editor.language()==input::Language::Unknown && !editor.accepts(U'ㄱ') && !editor.accepts(U'a'));
    sequence();
    interruptions();
    timeout(100);
    timeout(UINT32_MAX-15000u);
    failures();
    puts("PASS  base HID 1-6, automatic lock, stop, subscription, timeout, rollover and 12 send failures");
}
