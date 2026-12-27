#pragma once
#include "controller.hpp"
#include "neural_band/stream.hpp"

namespace bridge::band {
// Single controller task, after transport authentication and record decoding.
// receive() never emits keys. Call pump() after checking stop and link events.
class InputSession final : private Listener {
public:
    static constexpr unsigned capacity=8;
private:
    Controller &ctl;
    Listener &sensors;
    Stream rx;
    struct Event { Gesture gesture; uint32_t arrival; };
    std::array<Event,capacity> queue{};
    unsigned head=0,count=0;
    uint32_t epoch=0,interval=0;
    bool active=false;

    bool current(uint32_t id) const {
        return active && id==epoch && id==ctl.band.epoch;
    }
    void clear() { head=count=0; }
    void close() {
        active=false;
        rx.close();
        clear();
        ctl.disable();
    }
    void sync() {
        if(!ctl.armed() || interval!=ctl.interval()) clear();
        // An unfinished frame may predate this arm even within the same ms.
        if(interval!=ctl.interval()) rx.discardPartialInput();
        interval=ctl.interval();
    }
    void gesture(Gesture g,Stamp,uint32_t at) override {
        if(!ctl.armed() || (ctl.mode!=Mode::Gesture && ctl.mode!=Mode::Writing)) return;
        if(count==capacity) {
            ++overflows;
            clear();
            ctl.disable();
            return;
        }
        queue[(head+count)%capacity]={g,at};
        ++count;
    }
    // EMG has its own capture queue and does not authorize a gesture.
    void emg(const Packet &p) override { sensors.emg(p); }
    void gyro(std::array<int16_t,3> axes,Stamp s) override { sensors.gyro(axes,s); }
    void orientation(std::array<float,4> q,Stamp s) override { sensors.orientation(q,s); }
public:
    const Counters &stats;
    unsigned overflows=0;
    InputSession(Controller &c,Listener &listener)
        :ctl(c),sensors(listener),rx(c.band,*this),stats(rx.stats) {}
    InputSession(const InputSession&)=delete;
    InputSession& operator=(const InputSession&)=delete;

    unsigned queued() const { return count; }
    Bytes begin(uint32_t id,uint32_t now,Format verified={}) {
        auto requests=rx.begin(id,now,verified);
        if(!requests.size) return {};
        ctl.disable();
        clear();
        active=true;
        epoch=id;
        interval=ctl.interval();
        overflows=0;
        return requests;
    }
    void lost(uint32_t id,uint32_t now) {
        if(!current(id)) return;
        close();
        ctl.band.lost(now);
    }
    void revoke(uint32_t id) {
        if(!current(id)) return;
        close();
        ctl.band.block();
    }
    bool receive(uint32_t id,Bytes bytes,uint32_t now) {
        if(!current(id)) return false;
        sync();
        const auto failures=overflows;
        if(!rx.receive(id,bytes,now)) {
            close();
            return false;
        }
        return failures==overflows;
    }
    bool poll(uint32_t id,uint32_t now) {
        if(!current(id)) return false;
        if(!rx.poll(id,now)) {
            close();
            return false;
        }
        ctl.tick(now);
        sync();
        return true;
    }
    bool pump(uint32_t id,uint32_t now) {
        if(!poll(id,now) || !count) return false;
        const auto e=queue[head];
        head=(head+1)%capacity;
        --count;
        const bool accepted=ctl.event(id,size_t(e.gesture),e.arrival,now);
        if(!ctl.armed()) clear();
        return accepted;
    }
};
}
