#pragma once
#include <cstdint>

namespace bridge {
// Called by the board's polling loop, never by a sparse event callback.
struct LoopGuard {
    uint32_t last=0;
    bool started=false;
    bool stalled(uint32_t now) {
        bool missed=started && now-last>=500;
        last=now;
        started=true;
        return missed;
    }
};
}
