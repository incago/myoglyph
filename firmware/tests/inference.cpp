// Compiled by tests/test_models.py with generated sparse-label CNN/TCN weights.
#include "weights.hpp"
#include "../../tools/simulator/portable.hpp"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc,char** argv) {
    using namespace bridge;
    assert(argc==2);
    std::ifstream input(argv[1],std::ios::binary);
    uint8_t bytes[Portable::limit+1];
    input.read(reinterpret_cast<char*>(bytes),sizeof(bytes));
    Portable portable;
    assert(portable.load(bytes,unsigned(input.gcount())));
    Classifier model(trained);
    static_assert(model.scratchBytes<=384);
    int n;
    while(std::cin>>n) {
        Features x{};
        x[0]=n;
        for(unsigned i=1;i<x.size();i++) {
            if(!(std::cin>>n)) return 2;
            x[i]=n;
        }
        const auto result=model.predict(x);
        const auto loaded=portable.predict(x,false);
        assert(result.id==loaded.id && result.gap==loaded.gap);
        assert(portable.predict(x,true).id==-1);
        std::cout<<result.id<<" "<<result.gap<<"\n";
    }
}
