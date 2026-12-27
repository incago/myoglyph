#pragma once
#include <array>
#include <algorithm>
#include <cstdint>

namespace bridge {
// For overlapping classifier windows, never discrete band taps or dial events.
// Call reset() on lock, disconnect or source change. No output sink is attached.
class ContinuousGesture {
public:
    enum class Transition { RequireRest, AllowChange, Vote, EvidenceVote };
    enum class Strength { Weak, Normal, Strong };
    static constexpr uint8_t rejected=0, rest=1;
    static constexpr uint32_t hopMs=100;
    // Minimum age in decision ticks within the same rolling vote window.
    struct Confirmation {
        uint8_t switchTicks;
        uint8_t afterRestStrongTicks;
    };

    explicit ContinuousGesture(Transition mode=Transition::RequireRest):mode_(mode) {}
    explicit ContinuousGesture(Confirmation timing):mode_(Transition::EvidenceVote),timing_(timing) {}
    void reset() {
        started=false;
        ready=false;
        held=candidate=run=0;
        clearVotes();
    }

    bool hasRest() const { return ready; }
    uint8_t heldLabel() const { return held; }

    // 0 means no evidence, 1 is positively identified rest, 2+ are commands.
    // A discontinuity cannot release a held gesture or complete a candidate.
    uint8_t push(uint32_t endMs,uint8_t label,Strength strength=Strength::Normal) {
        if(started && endMs-last!=hopMs) reset();
        started=true;
        last=endMs;
        const bool evidence=mode_==Transition::EvidenceVote;
        const bool weak=strength==Strength::Weak;
        // Weaker rest evidence is only useful on startup, never for rearming.
        if(weak && (!evidence || (label==rest && ready))) label=rejected;
        if(mode_==Transition::Vote || evidence) {
            history[index]=label;
            strong[index]=strength==Strength::Strong?label:rejected;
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
        if(!ready || held==label || weak) return 0;
        if(held && mode_==Transition::RequireRest) return 0;
        if(mode_==Transition::Vote || evidence) {
            if(std::count(history.begin(),history.end(),label)<8) return 0;
            if(evidence && std::count(strong.begin(),strong.end(),label)<3) return 0;
            // No pending command. Recheck all conditions on the current prediction.
            if(evidence && !confirmed(label)) return 0;
            clearVotes();
        } else if(run<(held?3:2)) return 0;
        held=label;
        return label;
    }
private:
    Transition mode_;
    Confirmation timing_{0,0};
    std::array<uint8_t,12> history{},strong{};
    unsigned index=0;
    bool confirmed(uint8_t label) const {
        const auto minimum=held?timing_.switchTicks:timing_.afterRestStrongTicks;
        if(!minimum) return true;
        const auto& votes=held?history:strong;
        // index points to the oldest slot. Blank slots cannot match a command.
        for(unsigned age=minimum;age<votes.size();++age) {
            if(votes[(index+votes.size()-1-age)%votes.size()]==label) return true;
        }
        return false;
    }
    void clearVotes() { history.fill(0); strong.fill(0); index=0; }
    uint32_t last=0;
    uint8_t held=0,candidate=0,run=0;
    bool started=false,ready=false;
};
}
