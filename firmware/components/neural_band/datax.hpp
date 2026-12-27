#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace bridge::band {
struct Bytes {
    const uint8_t *data=nullptr;
    size_t size=0;
};

// Input boundary: authenticated, unpadded application bytes. Never raw BLE SDUs.
class DataX {
    uint8_t buffer[1024]{};
    size_t used=0;
    uint32_t started=0;
    struct Channel { uint16_t id; uint32_t kind; };
    Channel types[16]{};
    size_t count=0;

    static uint16_t be16(const uint8_t *p) { return (uint16_t(p[0])<<8)|p[1]; }
    template<class Handler>
    bool dispatch(Handler &handler) {
        const uint16_t id=be16(buffer+2);
        size_t slot=0, offset=4;
        while(slot<count && types[slot].id!=id) ++slot;
        if(buffer[0]&0x80) {
            uint32_t kind;
            do {
                if(used-offset<4) return false;
                kind=(uint32_t(be16(buffer+offset))<<16)|be16(buffer+offset+2);
                offset+=4;
            } while(kind&0x80000000u);
            if(slot==sizeof(types)/sizeof(*types)) return false;
            types[slot]={id,kind};
            if(slot==count) ++count;
        }
        return handler(id,slot<count ? types[slot].kind : 0,Bytes{buffer+offset,used-offset},started);
    }
public:
    void reset() {
        std::memset(buffer,0,sizeof(buffer));
        used=count=0;
    }
    bool partial() const { return used!=0; }
    bool expired(uint32_t now) const { return partial() && now-started>=1000; }
    // Abort the session on false. Never search for another header in invalid bytes.
    template<class Handler>
    bool feed(Bytes chunk,uint32_t now,Handler handler) {
        if(expired(now) || (!chunk.data && chunk.size)) return false;
        while(chunk.size) {
            if(!used) started=now;
            size_t end=used<4 ? 4 : 4+(be16(buffer)&0x7fff);
            if(end>sizeof(buffer)) return false;
            size_t n=end-used;
            if(n>chunk.size) n=chunk.size;
            std::memcpy(buffer+used,chunk.data,n);
            chunk.data+=n; chunk.size-=n; used+=n;
            if(used<4) continue;
            end=4+(be16(buffer)&0x7fff);
            if(end>sizeof(buffer)) return false;
            if(used==end) {
                if(!dispatch(handler)) return false;
                used=0;
            }
        }
        return true;
    }
};

// Small protobuf subset. Skip extensions, reject duplicate singular fields and
// wrong wire types for fields consumed by the caller.
struct Fields {
    uint64_t numbers[13]{};
    Bytes blobs[13]{};
    unsigned integers=0,strings=0;
    bool has(unsigned i) const { return integers&(1u<<i); }
    bool parse(Bytes b,unsigned numericMask,unsigned bytesMask) {
        auto read=[&](uint64_t &value) {
            value=0;
            for(unsigned shift=0;shift<=63 && b.size;shift+=7) {
                uint8_t next=*b.data++;
                --b.size;
                if(shift==63 && next>1) return false;
                value|=uint64_t(next&127)<<shift;
                if(next<128) return !shift || next!=0;
            }
            return false;
        };
        while(b.size) {
            uint64_t tag,v=0;
            if(!read(tag) || tag<8 || tag>UINT32_MAX) return false;
            unsigned id=tag>>3, wire=tag&7;
            unsigned bit=id<13 ? 1u<<id : 0;
            if((integers|strings)&bit) return false;
            if((numericMask&bit) && wire!=0) return false;
            if((bytesMask&bit) && wire!=2) return false;
            if(wire==0 || wire==2) {
                if(!read(v)) return false;
            } else if(wire==1 || wire==5) v=wire==1 ? 8 : 4;
            else return false;
            if(wire==0) {
                if(numericMask&bit) { numbers[id]=v; integers|=bit; }
            } else {
                if(v>b.size) return false;
                if(bytesMask&bit) { blobs[id]={b.data,size_t(v)}; strings|=bit; }
                b.data+=v; b.size-=v;
            }
        }
        return true;
    }
};
constexpr unsigned field(unsigned id) { return 1u<<id; }
}
