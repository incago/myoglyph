#pragma once
#include <cstdint>
namespace bridge {
// Re-entering the foreground or connecting a host cancels a long idle interval.
struct BatterySchedule {
    uint32_t last=0;
    bool started=false, slow=false;
    bool due(uint32_t now,bool asleep,bool connected) {
        const bool idle=asleep && !connected;
        if(started && !(slow && !idle) && now-last<(idle?60000u:10000u)) return false;
        last=now;
        started=true;
        slow=idle;
        return true;
    }
};
struct Backlight {
    uint32_t last=0;
    bool asleep=false, dim=false;
    static constexpr uint8_t normal=65, reduced=20;
    uint8_t level=normal, seconds=30;
    uint8_t brightness() const { return asleep?0:(dim?reduced:level); }
    // A wake press is consumed, never interpreted as an input.
    bool update(uint32_t now, bool pressed, bool keepOn) {
        bool wake=asleep && pressed;
        if (pressed || keepOn) { last=now; asleep=false; }
        else if(now-last>=seconds*1000u) asleep=true;
        dim=!asleep && now-last>=seconds*500u;
        return wake;
    }
};
}
