#pragma once
#include "input_controller/controller.hpp"
#include "bluetooth_hid/radio.h"
#include <cstring>
namespace stick {
using namespace bridge;
struct View {
    Mode mode;
    radio_status link;
    int charge;
    bool armed;
    uint8_t brightness;
    unsigned steps, test, heapKB, ramKB, stack, sent, errors;
    const char *gesture, *action, *notice;
    char preview[40]{};
};

// Text pointers are stable literals. Only redraw on a visible change.
// Never compare struct padding or wake the display for background telemetry.
inline bool changed(const View& a,const View& b) {
    if(a.brightness!=b.brightness) return true;
    if(!a.brightness) return false;
    if(a.mode!=b.mode || a.charge!=b.charge || a.armed!=b.armed ||
       a.link.reports!=b.link.reports || a.link.pairing!=b.link.pairing ||
       a.link.connected!=b.link.connected || a.link.band!=b.link.band ||
       a.link.pin!=b.link.pin || a.notice!=b.notice) return true;
    switch(b.mode) {
        case Mode::Debug: return a.heapKB!=b.heapKB || a.ramKB!=b.ramKB ||
            a.stack!=b.stack || a.sent!=b.sent || a.errors!=b.errors;
        case Mode::KeyTest: return a.steps!=b.steps || a.test!=b.test;
        case Mode::Gesture: return a.gesture!=b.gesture || a.action!=b.action;
        case Mode::Writing: return std::strcmp(a.preview,b.preview)!=0;
        default: return false;
    }
}
}
