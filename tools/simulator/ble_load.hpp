#pragma once
#include "virtual_band.hpp"
#include <algorithm>

// Synthetic discrete-event workload, shared by the CLI and offline WASM.
// No device transport. All schedule units are half-milliseconds.
namespace bridge::load {
struct Config {
    unsigned phonePhase=10, cpuTicks=4, packetsPerEvent=2, pauseTicks=0;
    unsigned bandInterval=30, phoneInterval=30, gestureInterval=240;
    bool valid() const {
        return phonePhase<phoneInterval && cpuTicks>=1 && cpuTicks<=40 &&
            packetsPerEvent>=1 && packetsPerEvent<=4 && pauseTicks<=4000 &&
            bandInterval>=15 && bandInterval<=120 && phoneInterval>=15 && phoneInterval<=120 &&
            gestureInterval>=200 && gestureInterval<=2000;
    }
};
struct Result {
    unsigned generated=0, radioLoss=0, cpuLoss=0, processed=0, windows=0;
    unsigned rxPeak=0, txPeak=0, missedBand=0, missedPhone=0;
    unsigned requested=0, keyboard=0, mouse=0, p95=0, maxAge=0, maxEmg=0;
    unsigned gaps=0, locked=0;
    unsigned delivered() const { return keyboard+mouse; }
};

template<class T,unsigned N>
struct Fifo {
    T data[N]{};
    unsigned head=0, count=0;
    bool push(const T& value) {
        if(count==N) return false;
        data[(head+count++)%N]=value;
        return true;
    }
    const T& first() const { return data[head]; }
    T pop() {
        const auto value=data[head];
        head=(head+1)%N;
        --count;
        return value;
    }
};

class Simulation final: private Sink, private band::Listener {
    static constexpr unsigned duration=24000;
    Controller ctl{*this};
    VirtualBand bandLink{ctl,this};
    Fifo<unsigned,16> source;
    Fifo<unsigned,4> inFlight;
    unsigned arrival=0;
    Fifo<Packet,8> rx;
    struct Pair { unsigned captured; uint8_t id; };
    Fifo<Pair,4> tx;
    unsigned latencies[duration/200]{};
    unsigned captured=0, radioFree=0, cpuFree=0;
    Report down{};
    Result stats;
    Window window;
    Packet processing{};
    bool working=false;

    void emg(const Packet& packet) override {
        if(!rx.push(packet)) ++stats.cpuLoss;
        stats.rxPeak=std::max(stats.rxPeak,rx.count);
    }
    // Reserve a complete press/release pair. Never deliver an orphan press.
    bool send(const Report& report) override {
        if(!down.id) {
            if(report.data==report.release().data) return false;
            down=report;
            return true;
        }
        const auto press=down;
        down={};
        if(report.id!=press.id || report.length!=press.length ||
           report.data!=press.release().data || !tx.push({captured,press.id})) return false;
        stats.txPeak=std::max(stats.txPeak,tx.count);
        return true;
    }
    void lock() {
        ctl.disable();
        tx.count=0;
        stats.locked=1;
    }
    void complete(unsigned t) {
        working=false;
        ++stats.processed;
        stats.maxEmg=std::max(stats.maxEmg,t-unsigned(processing.us/500));
        // Only accept a complete, consecutive half-second of ADC data.
        if(processing.seq%64==0) window.start(fixture::format);
        window.push(processing);
        Features x{};
        if(processing.seq%64==63 && window.finish(x)) ++stats.windows;
    }
    void phone(unsigned t) {
        if(radioFree>t) { ++stats.missedPhone; return; }
        const auto pair=tx.pop();
        const unsigned age=t+2-pair.captured;
        latencies[stats.delivered()]=age;
        if(pair.id==1) ++stats.keyboard;
        else ++stats.mouse;
        stats.maxAge=std::max(stats.maxAge,age);
        radioFree=t+2;
    }
    void reserveBand(unsigned t,const Config& c) {
        if(radioFree>t) { ++stats.missedBand; return; }
        const auto n=std::min(source.count,c.packetsPerEvent);
        for(unsigned i=0;i<n;i++) inFlight.push(source.pop());
        arrival=t+3;
        radioFree=t+3*n;
    }
    bool receive(unsigned t) {
        const auto seq=inFlight.pop();
        arrival+=3;
        auto packet=fixture::signal(seq%fixture::packets,fixture::Pattern::Writing);
        packet.seq=seq;
        packet.us=fixture::timeUs(seq);
        return bandLink.packet(packet,t/2);
    }
public:
    // Each run owns a fresh controller. Only an explicit lab start arms it.
    bool run(Config c,Result &out) {
        if(!c.valid() || stats.generated) return false;
        ctl.host(3);
        ctl.setMode(Mode::Gesture);
        if(!ctl.mapping.assign(1,"click") || !bandLink.connect(0) || !ctl.arm(0)) return false;
        unsigned next=0;
        // One extra second drains bounded queues without generating more work.
        for(unsigned t=0;t<duration+2000;t++) {
            if(t<duration && fixture::timeUs(stats.generated)<=t*500u) {
                if(!source.push(stats.generated)) ++stats.radioLoss;
                ++stats.generated;
            }
            if(inFlight.count && t==arrival && !receive(t)) return false;
            if(working && t>=cpuFree) complete(t);
            if(tx.count && t+2-tx.first().captured>400) lock();
            if(!working && next<duration && t>=next) {
                captured=next;
                const unsigned gesture=stats.requested++%2;
                next+=c.gestureInterval;
                if(ctl.armed() && !bandLink.input(gesture,t/2,t/2-captured/2)) lock();
            }
            // One radio. A simultaneous pending phone event wins ties.
            if(tx.count && t%c.phoneInterval==c.phonePhase &&
               !(t>=8000 && t<8000+c.pauseTicks)) phone(t);
            if(source.count && t%c.bandInterval==0) reserveBand(t,c);
            if(!working && rx.count) {
                processing=rx.pop();
                cpuFree=t+c.cpuTicks;
                working=true;
            }
        }
        if(working || inFlight.count || source.count || rx.count || tx.count || down.id) return false;
        stats.gaps=bandLink.stream.stats.emgGaps;
        const auto n=stats.delivered();
        std::sort(latencies,latencies+n);
        if(n) stats.p95=latencies[(n*95-1)/100];
        ctl.disable();
        out=stats;
        return stats.generated==stats.radioLoss+stats.cpuLoss+stats.processed;
    }
};
}
