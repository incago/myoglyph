#include "input_controller/loop_guard.hpp"
#include "../../tools/simulator/virtual_band.hpp"
#include <cassert>
#include <cstdio>
using namespace bridge;

struct Audit final: Sink {
    unsigned reports=0;
    bool send(const Report&) override { ++reports; return true; }
};

int main() {
    LoopGuard guard;
    assert(!guard.stalled(UINT32_MAX-200));
    assert(!guard.stalled(298));
    assert(guard.stalled(798) && !guard.stalled(808));
    Audit sink;
    Controller c(sink);
    VirtualBand band(c);
    auto &link=c.band;
    c.setMode(Mode::Writing);
    c.host(1);
    // Run 60 virtual days, dropping a pending batch once per hour. Deliberate
    // timestamp jumps cross uint32_t rollover without sleeping on the host.
    for(uint64_t hour=0;hour<60*24;hour++) {
        uint32_t t=uint32_t(hour*3600000);
        if(!hour) assert(band.connect(t));
        c.tick(t);
        assert(!c.armed() && !c.pending() && link.ready() && !link.attempts);
        assert(c.arm(t));
        auto old=link.epoch;
        assert(c.edit(U'한',old,t) && c.confirm(old,t));
        assert(c.sendNext(t) && c.pending()==2);
        link.lost(t+10);
        link.lost(t+11);
        c.tick(t+12);
        assert(!c.armed() && !c.pending() && !c.draft().size() && link.attempts==1);
        assert(!link.tick(t+1009) && link.tick(t+1010));
        assert(band.connect(t+1010) && !c.armed() && !c.sendNext(t+1011));
        assert(!link.connected(old) && !c.edit(U'글',old,t+1012));
        assert(sink.reports==2*(hour+1));
    }
    // Each brief subscription uses up a retry. Stop after five attempts.
    uint32_t t=UINT32_MAX-500;
    link.stop();
    assert(band.connect(t));
    for(unsigned n=0;n<5;n++) {
        link.lost(t);
        t+=1000u<<n;
        assert(link.tick(t) && band.connect(t) && link.attempts==n+1);
    }
    link.lost(t);
    assert(link.stage==Stage::Blocked && !link.tick(t+60000) && !c.arm(t));
    for(Stage stage:{Stage::Scanning,Stage::Connecting,Stage::Authenticating,Stage::Subscribing}) {
        link.stop();
        link.scan();
        link.stage=stage;
        t=UINT32_MAX-500;
        link.tick(t);
        link.tick(t+9999);
        assert(link.stage==stage);
        link.tick(t+10000);
        assert(link.stage==Stage::Retry && !link.ready());
    }
    assert(link.timeouts==4);
    link.stop();
    link.scan();
    assert(link.found());
    link.tick(0);
    link.tick(60000);
    assert(link.stage==Stage::Found);
    assert(link.select(true) && link.connected(link.epoch));
    assert(!link.authenticated(link.epoch,false) && !link.tick(90000));
    assert(link.stage==Stage::Blocked);
    link.stop();
    assert(band.connect(t) && c.arm(t));
    assert(c.edit(U'한',link.epoch,t) && c.confirm(link.epoch,t));
    assert(c.sendNext(t+200));
    assert(!c.sendNext(t+431) && c.stalls==1 && !c.armed() && !c.pending());
    assert(sink.reports==2882);
    puts("PASS  60 virtual days, 1440 interrupted batches, rollover, flapping, timeouts and stalled output");
}
