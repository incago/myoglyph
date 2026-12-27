#pragma once
#include "model_bank.hpp"
#include "text_input/language.hpp"

namespace bridge {
// G5E1 uses one median and rejection radius per trained class. No heap,
// floating point or dependency on the order of the training examples.
class Latin final:public Engine {
    struct Center {
        Features x;
        uint16_t radius;
        uint8_t id;
    };
    static constexpr unsigned classes=input::alphabet(input::Language::English).size();
    Center centers[classes]{};
    unsigned count=0,minimum=0;
    bool mock=false;
public:
    static constexpr unsigned limit=40+67*classes+4;
    input::Language language() const override { return input::Language::English; }
    bool startStrokes(bool synthetic) const override { return count && synthetic==mock; }
    bool accepts(bool synthetic) const { return startStrokes(synthetic); }
    bool load(const uint8_t* data,unsigned n,bool strokes=false) {
        count=0;
        return strokes && data && n>=9 && decode(data,n,data[8]!=0);
    }
    bool decode(const uint8_t* data,unsigned n,bool synthetic) {
        count=0;
        if(!data || n<44 || n>limit || std::memcmp(data,"G5E1",4) ||
           data[8]!=unsigned(synthetic) || data[9]<2 || data[9]>classes ||
           data[10]<1 || data[10]>100 || data[11] || n!=44u+67u*data[9] ||
           models::get32(data+4)!=models::crc(data+8,n-8)) return false;
        for(unsigned i=0;i<data[9];i++) {
            const auto* p=data+44+67*i;
            auto& c=centers[i];
            c.id=p[0];
            c.radius=uint16_t(p[1]+256u*p[2]);
            if(c.id>=classes || (i && c.id<=centers[i-1].id) ||
               !c.radius || c.radius>64*127) return false;
            unsigned peak=0;
            for(unsigned j=0;j<64;j++) {
                if(p[3+j]>127) return false;
                c.x[j]=int8_t(p[3+j]);
                peak=std::max(peak,unsigned(c.x[j]));
            }
            if(!peak) return false;
        }
        count=data[9]; minimum=data[10]; mock=synthetic;
        return true;
    }
    bool permitsRunner(int,const Features&) const override { return false; }
    Prediction predict(const Features& x,bool synthetic) const {
        return accepts(synthetic)?predict(x):Prediction{};
    }
    bool sameLabels(const Latin& other) const {
        if(count!=other.count) return false;
        for(unsigned i=0;i<count;i++) if(centers[i].id!=other.centers[i].id) return false;
        return true;
    }
    Prediction predict(const Features& x) const override {
        if(!count || *std::min_element(x.begin(),x.end())<0 ||
           *std::max_element(x.begin(),x.end())!=127) return {};
        unsigned first=8192,second=8192,best=0;
        for(unsigned i=0;i<count;i++) {
            unsigned distance=0;
            for(unsigned j=0;j<64;j++) {
                int d=int(x[j])-centers[i].x[j];
                distance+=unsigned(d<0?-d:d);
            }
            if(distance<first) { second=first; first=distance; best=i; }
            else second=std::min(second,distance);
        }
        if(first==second || first>centers[best].radius) return {};
        unsigned gap=(second-first)*100/second;
        if(gap<minimum) return {};
        return {centers[best].id,int(second-first),int(gap)};
    }
};
}
