#include "diagnostics/live_check.hpp"
#include <iostream>

int main() {
    using namespace bridge;
    using namespace check::habit;
    PortableHabits profile;
    if(!profile.load(packed,sizeof(packed),modelID,demoWriter,true)) return 1;
    Sample batch[96];
    while(std::cin>>std::ws && !std::cin.eof()) {
        for(unsigned i=0;i<96;i++) {
            auto& s=batch[i];
            if(!(std::cin>>s.id>>s.ms) || s.id!=i%24 || s.ms<50 || s.ms>1500) return 2;
            for(auto& x:s.x) {
                int n;
                if(!(std::cin>>n) || n<0 || n>127) return 2;
                x=int8_t(n);
            }
        }
        for(int q:{-8,-4,0,4,8}) {
            auto fit=refit(profile.value,q,q,batch);
            for(unsigned percent:{75,100,150}) {
                auto r=replay(profile.value,fit,q,percent,batch);
                std::cout<<q<<' '<<percent<<' '<<r.total<<' '<<r.fixed<<' '<<r.aligned<<' '
                         <<r.live<<' '<<r.harmed<<' '<<r.rejected<<' '<<r.scale<<'\n';
            }
        }
    }
}
