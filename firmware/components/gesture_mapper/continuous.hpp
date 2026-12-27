#pragma once
#include <array>
#include <algorithm>
#include <cstdint>

namespace bridge {
// For overlapping classifier windows, never discrete band taps or dial events.
// Call reset() on lock, disconnect or source change. No output sink is attached.
class ContinuousGesture {
public:
    enum class Transition { RequireRest, AllowChange, Vote };
    static constexpr uint8_t rejected=0, rest=1;
    static constexpr uint32_t hopMs=100;

    explicit ContinuousGesture(Transition mode=Transition::RequireRest):mode_(mode) {}
    void reset() {
        started=false;
        ready=false;
        held=candidate=run=0;
        clearVotes();
    }

    // 0 means no evidence, 1 is positively identified rest, 2+ are commands.
    // A discontinuity cannot release a held gesture or complete a candidate.
    uint8_t push(uint32_t endMs,uint8_t label) {
        if(started && endMs-last!=hopMs) reset();
        started=true;
        last=endMs;
        if(mode_==Transition::Vote) {
            history[index]=label;
            index=(index+1)%history.size();
        }
        if(candidate!=label || label==rejected) {
            candidate=label;
            run=0;
        }
        if(label==rejected) return 0;
        if(run<3) ++run;
        if(label==rest) {
            if(run==3) { ready=true; held=0; clearVotes(); }
            return 0;
        }
        if(!ready || held==label) return 0;
        if(held && mode_==Transition::RequireRest) return 0;
        if(mode_==Transition::Vote) {
            if(std::count(history.begin(),history.end(),label)<8) return 0;
            clearVotes();
        } else if(run<(held?3:2)) return 0;
        held=label;
        return label;
    }
private:
    Transition mode_;
    std::array<uint8_t,12> history{};
    unsigned index=0;
    void clearVotes() { history.fill(0); index=0; }
    uint32_t last=0;
    uint8_t held=0,candidate=0,run=0;
    bool started=false,ready=false;
};
}
