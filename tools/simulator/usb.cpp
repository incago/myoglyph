#include "device_config/usb.hpp"
#include <cstdio>
#include <fstream>
#include <string>

using namespace bridge;
struct Files {
    unsigned mode=0;
    void select(unsigned kind) { mode=kind; }
    unsigned available() { return 0; } // no NVS in the simulator
    std::string name(unsigned slot) {
        return std::to_string(mode)+(slot?"B":"A");
    }
    models::Read read(unsigned slot,uint8_t* data,unsigned& n) {
        std::ifstream f(name(slot),std::ios::binary);
        if(!f) return errno==ENOENT?models::Read::Empty:models::Read::Error;
        f.read(reinterpret_cast<char*>(data),models::capacity);
        n=unsigned(f.gcount());
        if(f.bad()) return models::Read::Error;
        return f.peek()==EOF?models::Read::Data:models::Read::Damaged;
    }
    bool write(unsigned slot,const uint8_t* data,unsigned n) {
        if(!(mode%2)) return false;
        std::ofstream f(name(slot),std::ios::binary);
        f.write(reinterpret_cast<const char*>(data),n);
        f.close();
        return bool(f);
    }
    bool save(unsigned level,unsigned seconds) {
        std::ofstream f("screen");
        f<<level<<' '<<seconds;
        f.close();
        return bool(f);
    }
};

int main(int argc,char**) {
    Files files;
    Backlight light;
    unsigned level,seconds;
    if(std::ifstream("screen")>>level>>seconds && usb::valid(level,seconds)) {
        light.level=level; light.seconds=seconds;
    }
    usb::Link<Files> link;
    uint32_t now=0;
    for(int c;(c=std::getchar())!=EOF;) {
        // Test controls outside the printable protocol.
        if(c==1) { now+=4001; continue; }
        if(c==2) { link.tick(now,false,false); continue; }
        link.tick(now,true,argc==1);
        if(auto result=link.feed(char(c),now,files,light)) {
            std::puts(result);
            std::fflush(stdout);
        }
    }
}
