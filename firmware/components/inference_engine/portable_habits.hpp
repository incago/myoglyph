#pragma once
#include "habits.hpp"

namespace bridge {
struct PortableHabits {
    static constexpr unsigned size=72+24*66+4;
    Habits value{};
    unsigned count=0;
    bool load(const uint8_t* data,unsigned length,const uint8_t* model,const uint8_t* writer,bool synthetic) {
        value={};
        count=0;
        const uint8_t prefix[]={'G','5','P','1',uint8_t(synthetic),0,0,0};
        if(!data || length!=size || !model || !writer ||
           !std::equal(prefix,prefix+8,data) || !std::equal(model,model+32,data+8) ||
           !std::equal(writer,writer+32,data+40)) return false;
        uint32_t crc=~0u;
        for(unsigned i=0;i<size-4;i++) {
            crc^=data[i];
            for(int j=0;j<8;j++) crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
        }
        for(unsigned i=0;i<4;i++) if(data[size-4+i]!=uint8_t((~crc)>>(8*i))) return false;
        unsigned valid=0;
        for(unsigned i=0;i<24;i++) {
            auto row=data+72+i*66;
            unsigned ms=row[0]+256u*row[1];
            auto peak=*std::max_element(row+2,row+66);
            if(!ms && !peak) continue;
            if(ms<50 || ms>1500 || !peak || peak>127) return false;
            ++valid;
        }
        if(valid<2) return false;
        for(unsigned i=0;i<24;i++) {
            auto row=data+72+i*66;
            value.patterns[i].ms=row[0]+256u*row[1];
            std::copy_n(row+2,64,value.patterns[i].center.begin());
        }
        count=valid;
        return true;
    }
};
}
