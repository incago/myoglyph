#include "gesture_mapper/continuous.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using Gate=bridge::ContinuousGesture;

static void replay(Gate::Transition mode) {
    Gate gate(mode);
    uint32_t now=UINT32_MAX-450;
    auto next=[&](uint8_t value) {
        now+=100;
        return gate.push(now,value);
    };
    auto quiet=[&](std::initializer_list<int> values) {
        for(auto v:values) assert(!next(v));
    };
    quiet({2,2,2,1,1,2,2,1,1,1,2,0,2}); // cold start and rollover
    assert(next(2)==2);
    for(unsigned i=0;i<600;++i) assert(!next(2));
    quiet({0,0,0,2,2,1,1,2,2,3,3,2,2,3,3}); // reject, brief rest, noisy switch
    assert(next(3)==(mode==Gate::Transition::AllowChange?3:0));
    quiet({3,3,1,1,1,2});
    assert(next(2)==2);
    quiet({1,1,1,2});
    now+=100; // missing prediction, no completion or repeat after recovery
    quiet({2,2,2,1,1,1,2});
    assert(!gate.push(now,2)); // repeated timestamp
    quiet({2,2,2,1,1,1,2});
    gate.reset();
    quiet({2,2,2,1,1,1,2});
    assert(next(2)==2);
}
static void voting() {
    Gate gate(Gate::Transition::Vote);
    uint32_t now=0;
    auto next=[&](uint8_t value) { now+=100; return gate.push(now,value); };
    auto quiet=[&](std::initializer_list<int> values) {
        for(auto v:values) assert(!next(v));
    };
    quiet({2,2,2,2,2,2,2,2,1,1,1});
    quiet({2,2,0,2,2,0,2,0,2,0,2}); // 7 of the last 11
    assert(next(2)==2);
    for(unsigned i=0;i<600;++i) assert(!next(2));
    quiet({1,1,0,2,2,2,2,2,2,2,2}); // short rest never releases
    quiet({3,3,3,3,3,3,3});
    assert(next(3)==3);
    quiet({1,1,1,3,3,3,3,3,3,3});
    assert(next(3)==3);
    quiet({4,4,4,4,4,4,4,0,0,0,0,0,0,4}); // votes age out
    now+=100;
    quiet({4,4,4,4,4,4,4,4,4,1,1,1,4,4,4,4,4,4,4});
    assert(next(4)==4);
}
static void evidenceVoting() {
    Gate gate(Gate::Transition::EvidenceVote);
    using S=Gate::Strength;
    uint32_t now=UINT32_MAX-400;
    auto next=[&](uint8_t label,S strength) {
        now+=Gate::hopMs;
        return gate.push(now,label,strength);
    };
    auto quiet=[&](unsigned n,uint8_t label,S strength) {
        while(n--) assert(!next(label,strength));
    };
    quiet(10,2,S::Strong);
    quiet(2,1,S::Weak);
    assert(!gate.hasRest());
    quiet(1,1,S::Normal);
    assert(gate.hasRest());
    quiet(10,2,S::Weak);
    quiet(2,2,S::Strong);
    quiet(2,2,S::Normal); // eight votes alone cannot fire
    assert(next(2,S::Strong)==2);
    quiet(3,1,S::Weak);
    quiet(20,2,S::Strong);
    assert(gate.heldLabel()==2); // weak rest cannot release
    quiet(3,3,S::Strong);
    quiet(5,3,S::Weak); // enough votes, but weak evidence cannot trigger
    assert(next(3,S::Normal)==3);
    quiet(3,1,S::Normal);
    assert(!gate.heldLabel());
    quiet(3,3,S::Strong);
    quiet(12,3,S::Weak);
    quiet(1,3,S::Normal); // strong votes have expired
    quiet(2,3,S::Strong);
    now+=Gate::hopMs;
    quiet(12,3,S::Strong);
    assert(!gate.hasRest());
    quiet(3,1,S::Normal);
    quiet(7,3,S::Strong);
    assert(next(3,S::Strong)==3);
}
int main() {
    replay(Gate::Transition::RequireRest);
    replay(Gate::Transition::AllowChange);
    voting();
    evidenceVoting();
    std::puts("PASS  continuous gesture hold, release, direct change, gap, reset and rollover");
}
