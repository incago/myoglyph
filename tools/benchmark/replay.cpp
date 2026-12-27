#include "weights.hpp"
#include "diagnostics/counters.hpp"
#include "../simulator/portable.hpp"
#include <fstream>
#include <chrono>
#include <iostream>
#include <vector>
using namespace bridge;
template<class W> bool sourceIsMock(const W& w) { return w.synthetic; }
template<class W,unsigned N> bool sourceIsMock(const Calibrated<W,N>& w) { return w.network.synthetic; }
int main(int argc,char** argv) {
#ifdef GLASS5IDE_STROKES
    static_assert(stroke_features);
    constexpr bool strokes=true;
#else
    constexpr bool strokes=false;
#endif
    Portable portable;

    if(argc==2) {
        std::ifstream input(argv[1],std::ios::binary);
        uint8_t bytes[Portable::limit+1];
        input.read(reinterpret_cast<char*>(bytes),sizeof(bytes));
        if(!portable.load(bytes,unsigned(input.gcount()),strokes)) return 7;
    }
    Classifier model(trained);
    int expected;
    Measure preprocess, inference;
    std::vector<Features> inputs;
    using Clock=std::chrono::steady_clock;
    while (std::cin>>expected) {
        int features[64];
        for(auto &v:features) if(!(std::cin>>v)) return 2;
        Features x;
        auto begin=Clock::now();
        if constexpr(strokes) {
            for(int i=0;i<64;i++) x[i]=features[i];
        } else {
            Packet packets[64];
            for(auto &p:packets) {
                if(!(std::cin>>p.seq>>p.us)) return 2;
                for(auto &s:p.adc) if(!(std::cin>>s)) return 2;
            }
            Window w;
            begin=Clock::now();
            w.start({2048,8,16,16,0});
            for(auto &p:packets) if(!w.push(p)) return 3;
            if(!w.finish(x)) return 4;
        }
        auto ready=Clock::now();
        auto result=model.predict(x);
        auto end=Clock::now();
        for(int i=0;i<64;i++) if(x[i]!=features[i]) return 5;
        if(result.id!=expected) return 6;
        if(argc==2) {
            auto loaded=portable.predict(x,sourceIsMock(trained));
            if(loaded.id!=result.id || loaded.gap!=result.gap || loaded.margin!=result.margin) return 8;
        }
        inputs.push_back(x);
        preprocess.record(std::chrono::duration_cast<std::chrono::nanoseconds>(ready-begin).count());
        inference.record(std::chrono::duration_cast<std::chrono::nanoseconds>(end-ready).count());
    }
    if(inputs.empty() || !std::cin.eof()) return 9;
    // Time only the classifier on this host, without window preparation or I/O.
    // The volatile sink keeps repeated inference observable in optimized builds.
    volatile int sink=0;
    std::array<int64_t,11> times{};
    const size_t rounds=4096/inputs.size()+1;
    for(auto &ns:times) {
        const auto start=Clock::now();
        for(size_t r=0;r<rounds;r++) for(const auto &x:inputs) sink=model.predict(x).id;
        const auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start);
        ns=elapsed.count()/int64_t(inputs.size()*rounds);
    }
    (void)sink;
    std::sort(times.begin(),times.end());
    std::cout<<(sourceIsMock(trained)?"MOCK":"RECORDED")<<" / host only: "<<inference.samples
             <<" matching windows, mean ns (features, inference) "<<preprocess.mean()<<", "<<inference.mean()
             <<", weights bytes "<<sizeof(trained)<<", hidden bytes "<<model.scratchBytes
             <<", host median ns "<<times[5]<<"\n";
    return 0;
}
