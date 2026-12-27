#include "ble_load.hpp"
#include <cassert>
#include <cstdio>
using namespace bridge::load;
Result simulate(const char *name,Config c) {
    Simulation lab;
    Result r;
    assert(lab.run(c,r));
    std::printf("%s: packets %u, RF loss %u, CPU loss %u, windows %u, HID %u/%u, p95 %.1f ms, max EMG %.1f ms, missed events %u/%u, gaps %u, lock %u\n",
        name,r.processed,r.radioLoss,r.cpuLoss,r.windows,r.delivered(),r.requested,
        r.p95/2.,r.maxEmg/2.,r.missedBand,r.missedPhone,r.gaps,r.locked);
    assert(r.generated==1536 && r.generated==r.processed+r.radioLoss+r.cpuLoss);
    assert(r.rxPeak<=8 && r.txPeak<=4 && r.maxAge<=400 && r.delivered()<=r.requested);
    return r;
}
int main() {
    const auto base=simulate("offset",{});
    assert(base.processed==1536 && base.windows==24 && !base.locked);
    assert(base.keyboard==50 && base.mouse==50 && base.p95==12 && base.maxAge==12);
    const auto clash=simulate("aligned",{0});
    assert(clash.missedBand==100 && clash.radioLoss==121 && clash.gaps>0);
    assert(clash.windows<base.windows && clash.delivered()==100 && !clash.cpuLoss);
    const auto busy=simulate("cpu",{10,20});
    assert(busy.cpuLoss==329 && !busy.radioLoss && !busy.gaps && busy.rxPeak==8);
    const auto pause=simulate("pause",{10,4,2,1000});
    assert(pause.locked && pause.delivered()==34 && pause.windows==24);
    const auto narrow=simulate("narrow",{10,4,1});
    assert(narrow.radioLoss==720 && !narrow.cpuLoss && !narrow.windows);
    const auto late=simulate("late",{2});
    assert(late.missedPhone && late.locked && !late.delivered());
    const auto jitter=simulate("unequal",{10,12,3,0,35,29,203});
    assert(jitter.p95<=jitter.maxAge && jitter.delivered()>0);
    Result out;
    assert(!Simulation{}.run({30},out) && !Simulation{}.run({0,0},out));
    assert(!Simulation{}.run({0,1,5},out) && !Simulation{}.run({0,1,1,0,0},out));
}
