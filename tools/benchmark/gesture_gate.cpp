// Local predictions only. One recording per invocation, no radio or HID.
#include "gesture_mapper/continuous.hpp"
#include <iostream>
#include <string_view>
using Gate=bridge::ContinuousGesture;

static int state(const Gate& gate) {
    // Post-decision state for offline scoring. -1 awaits rest, 0 is ready.
    return gate.hasRest()?int(gate.heldLabel()):-1;
}

int main(int argc,char** argv) {
    const bool early=argc==2 && std::string_view(argv[1])=="--early";
    const bool trace=early || (argc==2 && std::string_view(argv[1])=="--trace");
    if(argc!=1 && !trace) return 2;
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    Gate rest,change(Gate::Transition::AllowChange),vote(Gate::Transition::Vote);
    Gate evidence(Gate::Transition::EvidenceVote);
    Gate startup(Gate::Transition::Vote),weighted(Gate::Transition::EvidenceVote);
    Gate fast(Gate::Confirmation{8,0}),direct(Gate::Confirmation{9,0});
    Gate guarded(Gate::Confirmation{9,3});
    uint64_t end;
    int label,support=0,strong=0;
    while(std::cin>>std::ws && !std::cin.eof()) {
        if(!(std::cin>>end>>label) || end>UINT32_MAX || label < -1 || label>6) return 2;
        if(trace && (!(std::cin>>support>>strong) || support<0 || support>6 ||
                     (label>0 && support && support!=label) || (label<0 && support) ||
                     (strong && (strong!=1 || support<2 || support!=label)))) return 2;
        if(label==-1) {
            rest.reset();
            change.reset();
            vote.reset();
            evidence.reset();
            startup.reset();
            weighted.reset();
            fast.reset();
            direct.reset();
            guarded.reset();
            std::cout<<"0 0 0";
            if(early) std::cout<<" 0 0 0";
            if(trace) std::cout<<" 0 0 0 -1 -1";
        } else {
            std::cout<<unsigned(rest.push(end,label))<<' '<<unsigned(change.push(end,label))
                     <<' '<<unsigned(vote.push(end,label));
            if(trace) {
                const auto strength=strong?Gate::Strength::Strong:
                    (label==support?Gate::Strength::Normal:Gate::Strength::Weak);
                // Isolate the effects of initial rest and graded votes on the same stream.
                const bool weakRest=support==Gate::rest && label==Gate::rejected;
                std::cout<<' '<<unsigned(startup.push(end,weakRest && !startup.hasRest()?Gate::rest:label))
                         <<' '<<unsigned(weighted.push(end,weakRest?Gate::rejected:support,strength))
                         <<' '<<unsigned(evidence.push(end,support,strength));
                if(early) {
                    std::cout<<' '<<unsigned(fast.push(end,support,strength))
                             <<' '<<unsigned(direct.push(end,support,strength))
                             <<' '<<unsigned(guarded.push(end,support,strength));
                }
                std::cout<<' '<<state(vote)<<' '<<state(evidence);
            }
        }
        std::cout<<'\n';
    }
    return std::cin.eof()?0:2;
}
