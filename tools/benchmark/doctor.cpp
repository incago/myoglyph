// Exercise exactly the firmware serializer and model readers, without a radio.
#include "diagnostics/health.hpp"
#include "inference_engine/portable.hpp"
#include "inference_engine/portable_habits.hpp"
#include <cstring>
using namespace bridge;
int main(int argc,char** argv) {
    if(argc==2 && !std::strcmp(argv[1],"demo")) {
        Health h{1,127,78,132,99,24,0,0,0};
        radio_status radio{};
        radio.ready=radio.connected=radio.authenticated=true;
        radio.reports=7;
        radio.band=BAND_OK;
        for(unsigned t:{2000u,4000u,6000u}) {
            char line[384];
            int n=h.format(line,sizeof(line),t,radio,83,124000,112000,7850000,3400,false,0);
            if(n<0 || n>=int(sizeof(line))) return 1;
            std::puts(line);
        }
        return 0;
    }
    if(argc!=1) return 2;
    // Input has a two-byte little-endian size, the model and optionally
    // two independently computed IDs followed by the G5P record.
    uint8_t prefix[2],bytes[Portable::limit];
    if(std::fread(prefix,1,2,stdin)!=2) return 1;
    unsigned n=prefix[0]+256u*prefix[1];
    if(n<8 || n>sizeof(bytes) || std::fread(bytes,1,n,stdin)!=n) return 1;
    Portable model;
    if(!model.load(bytes,n,bytes[2]=='S')) return 1;
    uint8_t extra[64+PortableHabits::size+1];
    auto count=std::fread(extra,1,sizeof(extra),stdin);
    PortableHabits profile;
    if(count && (bytes[2]!='S' || count!=sizeof(extra)-1 ||
       !profile.load(extra+64,PortableHabits::size,extra,extra+32,bytes[5]!=0))) return 1;
    std::printf("%u %u\n",unsigned(bytes[7]),profile.count);
    return 0;
}
