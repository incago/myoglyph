#pragma once
#include "inference_engine/model_bank.hpp"

namespace bridge::models {
struct Memory {
    struct Slot { uint8_t bytes[capacity]{}; unsigned n=0; } slots[2];
    unsigned cutoff=capacity;
    Read read(unsigned i,uint8_t* out,unsigned& n) const {
        const auto& s=slots[i];
        n=s.n;
        std::memcpy(out,s.bytes,n);
        return n?Read::Data:Read::Empty;
    }
    bool write(unsigned i,const uint8_t* data,unsigned n) {
        auto& s=slots[i];
        s.n=std::min(cutoff,n);
        std::memcpy(s.bytes,data,s.n);
        return s.n==n;
    }
};
}
