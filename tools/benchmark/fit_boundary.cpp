// Synthetic only. Fit a shallow integer CART and choose a threshold on a
// separate stream. Output is a build fixture, never a personal weight file.
#include "emg_processor/boundary.hpp"
#include "irregular.hpp"
#include <cstdlib>
#include <iostream>
#include <vector>
using namespace bridge;
using namespace bridge::emg;
struct Example { BoundaryFeatures x; bool edge; };
using Samples=std::vector<Example>;

static Samples generate(unsigned sessions,unsigned base,uint32_t state) {
    Samples data;
    auto draw=[&](unsigned n) {
        state=state*1664525u+1013904223u;
        return unsigned((uint64_t(state)*n)>>32);
    };
    for(unsigned s=0;s<sessions;s++) {
        BoundaryFrame prev{};
        unsigned seq=80;
        auto shape=s%2?fixture::Shape::Mixed:fixture::Shape::NoFade;
        for(unsigned j=0;j<12;j++) {
            const unsigned id=draw(24),len=28+draw(69);
            for(unsigned i=0;i<len;i++) {
                auto p=fixture::irregular(seq++,id,i,len,base+12*s+j,shape);
                std::array<uint32_t,8> row{};
                for(unsigned k=8;k<128;k++)row[k%8]+=std::abs(int(p.adc[k])-int(p.adc[k-8]));
                auto frame=BoundaryFrame::measure(p,row);
                if(i || j)data.push_back({frame.compare(prev),!i});
                prev=frame;
            }
        }
    }
    return data;
}

static std::vector<BoundaryNode> nodes;
static double impurity(unsigned total,unsigned pos) {
    return double(pos)*(total-pos)/total;
}
static uint8_t fit(Samples::iterator first,Samples::iterator end,unsigned depth) {
    const unsigned n=end-first;
    const unsigned pos=std::count_if(first,end,[](const Example& e){return e.edge;});
    const auto root=uint8_t(nodes.size());
    nodes.push_back({255,uint8_t((255*pos+n/2)/n),0,0});
    if(depth==7 || !pos || pos==n) return root;
    double best=impurity(n,pos);
    unsigned field=0,cut=0;
    bool found=false;
    for(unsigned f=0;f<first->x.size();f++) {
        unsigned counts[256]{},hits[256]{};
        for(auto it=first;it!=end;it++) {
            ++counts[it->x[f]];
            hits[it->x[f]]+=it->edge;
        }
        unsigned l=0,p=0;
        for(unsigned t=0;t<255;t++) {
            l+=counts[t];p+=hits[t];
            if(l<8 || n-l<8)continue;
            double cost=impurity(l,p)+impurity(n-l,pos-p);
            if(cost<best) { best=cost;field=f;cut=t;found=true; }
        }
    }
    if(found) {
        auto split=std::partition(first,end,[&](const Example& e){return e.x[field]<=cut;});
        auto left=fit(first,split,depth+1);
        auto right=fit(split,end,depth+1);
        nodes[root]={uint8_t(field),uint8_t(cut),left,right};
    }
    return root;
}

int main() {
    auto train=generate(480,5100000,49357);
    fit(train.begin(),train.end(),0);
    BoundaryTree tree{nodes.data(),unsigned(nodes.size()),0};
    auto validation=generate(120,5200000,83971);
    unsigned positive[256]{},negative[256]{},edges=0;
    for(auto &e:validation) {
        ++(e.edge?positive:negative)[tree.score(e.x)];
        edges+=e.edge;
    }
    unsigned tp=0,fp=0;
    double best=0;
    for(unsigned t=255;t>0;t--) {
        tp+=positive[t];fp+=negative[t];
        // F0.5 favours precision: spurious splits can corrupt an entire phrase.
        double f=5.*tp/(edges+4.*(tp+fp));
        if(f>best) {best=f;tree.threshold=t;}
    }
    if(!tree.threshold || best<0.90) return 1;
    std::cerr<<"Synthetic boundary CART: "<<train.size()<<" train, "<<validation.size()
             <<" validation, "<<nodes.size()<<" nodes, cutoff "<<tree.threshold<<", F0.5 "<<best<<"\n";
    std::cout<<"inline constexpr emg::BoundaryNode boundaryNodes[]={\n";
    for(auto n:nodes)std::cout<<"{"<<int(n.field)<<","<<int(n.cut)<<","<<int(n.left)<<","<<int(n.right)<<"},\n";
    std::cout<<"};\ninline constexpr emg::BoundaryTree boundaryTree{boundaryNodes,"
             <<nodes.size()<<","<<tree.threshold<<"};\n";
}
