#pragma once
#include "portable.hpp"
#include <cstring>

namespace bridge::models {
// A record is G5B1, little-endian generation, original model and CRC32.
// The final checksum covers the generation as well as every payload byte.
constexpr unsigned overhead=12, capacity=Portable::limit+overhead;
enum class Read { Empty, Data, Damaged, Error };
enum class Update { Installed, Unchanged, Invalid, StorageError };

inline uint32_t crc(const uint8_t* bytes,unsigned n) {
    uint32_t value=~0u;
    for(unsigned i=0;i<n;i++) {
        value^=bytes[i];
        for(unsigned bit=0;bit<8;bit++) value=(value>>1)^((value&1)?0xedb88320u:0u);
    }
    return ~value;
}
inline uint32_t get32(const uint8_t* p) {
    uint32_t v=0;
    for(unsigned i=0;i<4;i++) v|=uint32_t(p[i])<<(8*i);
    return v;
}
inline void put32(uint8_t* p,uint32_t v) {
    for(unsigned i=0;i<4;i++) p[i]=uint8_t(v>>(8*i));
}

// A read error is not evidence of a free slot. Never overwrite an unreadable
// peer. Damaged records can be replaced only after selecting the intact copy.
template<class Decoder>
class BankFor {
    uint8_t buffer[capacity]{};
    bool strokes,synthetic;
    template<class Store,class Check>
    Read inspect(Store& store,unsigned slot,Check& check) {
        length=0;
        unsigned n=0;
        Read state=store.read(slot,buffer,n);
        if(state!=Read::Data) return state;
        if(n>=overhead+8 && n<=capacity && !std::memcmp(buffer,"G5Q1",4) &&
           get32(buffer+n-4)==crc(buffer,n-4)) {
            quarantined|=1u<<slot;
            return Read::Empty;
        }
        if(n<overhead+8 || n>capacity || std::memcmp(buffer,"G5B1",4) ||
           get32(buffer+n-4)!=crc(buffer,n-4) || !valid(buffer+8,n-overhead,check))
            return Read::Damaged;
        length=n-overhead;
        return Read::Data;
    }
    template<class Check>
    bool valid(const uint8_t* bytes,unsigned n,Check& check) {
        return model.load(bytes,n,strokes) && model.accepts(synthetic) && check(model);
    }
public:
    Decoder model;
    int active=-1;
    uint32_t generation=0;
    unsigned length=0, damaged=0, quarantined=0;
    bool ioError=false;
    BankFor(bool continuous,bool mock):strokes(continuous),synthetic(mock) {}
    const uint8_t* payload() const { return active<0?nullptr:buffer+8; }
    template<class Store,class Check>
    bool restore(Store& store,Check check,int skip=-1) {
        active=-1;
        generation=damaged=quarantined=0;
        ioError=false;
        for(unsigned i=0;i<2;i++) {
            if(int(i)==skip) continue;
            const auto state=inspect(store,i,check);
            if(state==Read::Error) ioError=true;
            if(state==Read::Damaged) damaged|=1u<<i;
            if(state!=Read::Data) continue;
            const auto version=get32(buffer+4);
            if(active<0 || int32_t(version-generation)>0) {
                active=int(i);
                generation=version;
            }
        }
        // Inspection reuses one parser. Restore the selected weights even
        // when a later slot failed the inference check.
        if(active>=0) {
            if(inspect(store,unsigned(active),check)==Read::Data && get32(buffer+4)==generation) return true;
            ioError=true;
        }
        active=-1;
        length=0;
        model.load(nullptr,0);
        return false;
    }
    // Mark only the failing record, retaining its bytes for diagnosis. The
    // caller has revalidated both slots and must restore after any write.
    template<class Store>
    bool quarantine(Store& store) {
        if(ioError || active<0) return false;
        std::memcpy(buffer,"G5Q1",4);
        put32(buffer+8+length,crc(buffer,8+length));
        return store.write(unsigned(active),buffer,length+overhead);
    }
    // Input must be a separate immutable buffer for the duration of the call.
    template<class Store,class Check>
    Update install(Store& store,const uint8_t* bytes,unsigned n,Check check) {
        const bool accepted=valid(bytes,n,check);
        restore(store,check);
        if(!accepted) return Update::Invalid;
        if(ioError) return Update::StorageError;
        if(active>=0 && n==length && !std::memcmp(payload(),bytes,n)) return Update::Unchanged;
        const unsigned target=active==0?1:0;
        const uint32_t next=generation+1;
        std::memcpy(buffer,"G5B1",4);
        put32(buffer+4,next);
        std::memcpy(buffer+8,bytes,n);
        put32(buffer+8+n,crc(buffer,8+n));
        const bool written=store.write(target,buffer,n+overhead);
        const bool loaded=restore(store,check);
        if(!written || !loaded || ioError || active!=int(target) || generation!=next ||
           length!=n || std::memcmp(payload(),bytes,n)) return Update::StorageError;
        return Update::Installed;
    }
};

using Bank=BankFor<Portable>;
struct FormatCheck { template<class Model> bool operator()(const Model&) const { return true; } };
}
