#pragma once
#include "diagnostics/emg_fixture.hpp"

namespace bridge {
// The demo CNN was trained on raw 500 ms clips with activity at different
// offsets. Wrap ONLY these synthetic clips in rest for onset/offset detection.
// Do not insert samples into DataX, the CNN input or recorded sensor files.
class MockTrial {
    emg::Activity detector;
    unsigned count=0;
    bool valid=false;
    void observe(const Packet &p) {
        auto r=detector.push(p);
        switch(r.event) {
            case emg::Event::None:
            case emg::Event::Ready:
            case emg::Event::Start: break;
            case emg::Event::Complete: ++count; break;
            default: valid=false;
        }
    }
public:
    void begin() {
        count=0;
        valid=detector.begin(fixture::format);
        for(unsigned i=0;i<emg::Activity::calibration;i++) observe(fixture::quiet(i));
    }
    void push(const Packet &p,unsigned index) {
        auto copy=p;
        copy.seq=index+emg::Activity::calibration;
        copy.us=fixture::timeUs(copy.seq);
        observe(copy);
    }
    bool finish() {
        for(unsigned i=0;i<48;i++) observe(fixture::quiet(emg::Activity::calibration+64+i));
        return detector.finish()==emg::Event::None && valid && count==1;
    }
};
}
