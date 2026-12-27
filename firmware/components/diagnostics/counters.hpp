#pragma once
#include <cstdint>
namespace bridge {
struct Measure {
    uint64_t total=0;
    uint32_t samples=0, worst=0;
    void record(uint32_t value) {
        ++samples; total+=value;
        if(value>worst) worst=value;
    }
    uint32_t mean() const { return samples ? total/samples : 0; }
};
}
