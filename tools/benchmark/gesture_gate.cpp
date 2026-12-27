// Local predictions only. One recording per invocation, no radio or HID.
#include "gesture_mapper/continuous.hpp"
#include <iostream>
using bridge::ContinuousGesture;

int main() {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    ContinuousGesture rest, change(ContinuousGesture::Transition::AllowChange);
    ContinuousGesture vote(ContinuousGesture::Transition::Vote);
    uint64_t end;
    int label;
    while(std::cin>>std::ws && !std::cin.eof()) {
        if(!(std::cin>>end>>label) || end>UINT32_MAX || label < -1 || label>6) return 2;
        if(label==-1) {
            rest.reset();
            change.reset();
            vote.reset();
            std::cout<<"0 0 0\n";
        } else {
            std::cout<<unsigned(rest.push(end,label))<<' '<<unsigned(change.push(end,label))
                     <<' '<<unsigned(vote.push(end,label))<<'\n';
        }
    }
    return std::cin.eof()?0:2;
}
