#include "virtual_band.hpp"
#include <iomanip>
#include <iostream>
#include <sstream>
using namespace bridge;
struct Monitor final: Sink {
    bool send(const Report &r) override {
        std::cout<<"HID["<<int(r.id)<<"]";
        for(unsigned i=0;i<r.length;i++)
            std::cout<<" "<<std::hex<<std::setw(2)<<std::setfill('0')<<int(r.data[i]);
        std::cout<<std::dec<<"\n"; return true;
    }
};
// Supported text consists of ASCII editing symbols and three-byte UTF-8
// Hangul. Check the entire line before accepting any part of it.
bool decode(std::string_view line,std::u32string &out) {
    while(!line.empty()) {
        const auto first=uint8_t(line[0]);
        char32_t cp=first;
        if(first<128) line.remove_prefix(1);
        else {
            if(line.size()<3 || (first&0xf0)!=0xe0 ||
               (line[1]&0xc0)!=0x80 || (line[2]&0xc0)!=0x80) return false;
            cp=((first&15)<<12)|((line[1]&63)<<6)|(line[2]&63);
            if(cp<0x800) return false;
            line.remove_prefix(3);
        }
        if(cp!=U'|' && !hangul::Keys(cp).size) return false;
        out.push_back(cp);
    }
    return !out.empty();
}
int main() {
    Monitor monitor;
    Controller c(monitor);
    VirtualBand band(c);
    std::cout<<"SIM ONLY / no radio, no keyboard injection\n"
        "connect | reject | drop | host-off | mode 0..5 | arm | stop | map index click | index | write ㅎㅏㄴㄱㅡㄹ | draft 한글 | undo | erase | cancel | commit | wait 30000 | quit\n";
    uint32_t clock=0;
    std::string line;
    while(std::getline(std::cin,line)) {
        std::istringstream in(line);
        std::string cmd,arg;
        in>>cmd>>arg;
        clock+=120;
        if(cmd=="quit") break;
        if(cmd=="connect" || cmd=="reject") {
            c.host(7);
            if(!band.connect(clock,cmd=="connect")) std::cout<<"Subscription blocked\n";
        } else if(cmd=="drop") band.stream.lost(c.band.epoch,clock);
        else if(cmd=="host-off") c.host(0);
        else if(cmd=="mode" && arg.size()==1 && arg[0]>='0' && arg[0]<='5') c.setMode(Mode(arg[0]-'0'));
        else if(cmd=="arm") c.arm(clock);
        else if(cmd=="stop") c.disable();
        else if(cmd=="wait") clock+=std::strtoul(arg.c_str(),nullptr,10);
        else if(cmd=="undo") c.edit(U'\b',c.band.epoch,clock);
        else if(cmd=="erase") c.eraseGlyph(c.band.epoch,clock);
        else if(cmd=="cancel") c.cancel();
        else if(cmd=="commit") {
            if(!c.confirm(c.band.epoch,clock)) std::cout<<"Commit blocked\n";
            while(c.pending()) {
                if(!c.sendNext(clock)) break;
                clock+=30;
            }
        } else if(cmd=="write" || cmd=="draft") {
            const auto pos=line.find_first_of(" \t",line.find(cmd)+cmd.size());
            std::u32string input;
            bool ok=pos!=line.npos && decode(std::string_view(line).substr(pos+1),input);
            if(ok && cmd=="draft") {
                auto trial=c.draft();
                for(auto ch:input) if(!trial.input(ch)) { ok=false; break; }
                if(ok) for(auto ch:input) if(!c.edit(ch,c.band.epoch,clock)) { ok=false; break; }
            } else if(ok) {
                if(input.find(U'|')!=input.npos) ok=false;
                for(auto ch:input) {
                    if(!ok) break;
                    const hangul::Keys keys(ch);
                    for(size_t j=0;j<keys.size;j++)
                        if(!c.write(keys.data[j],c.band.epoch,clock,true)) { ok=false; break; }
                }
            }
            if(!ok) std::cout<<"Input blocked\n";
        } else {
            std::string action; in>>action;
            for(size_t i=0;i<names.size();i++) {
                if(cmd=="map" && arg==names[i]) c.mapping.assign(i,action);
                if(cmd==names[i]) band.input(i,clock);
            }
        }
        c.tick(clock);
        if(c.band.stage==Stage::Scanning) band.connect(clock);
        if(c.draft().size()) {
            char text[3*hangul::Text::limit+1];
            c.draft().preview().utf8(text);
            std::cout<<"DRAFT "<<text<<(c.draft().boundary()?"|":"")<<"\n";
        }
        std::cout<<modes[unsigned(c.mode)]<<" | "<<(c.armed()?"ARMED":"LOCKED")
            <<" | band "<<(c.band.ready()?"on":"off")<<" | hid "<<(c.keyboard()?"on":"off")<<" | sent "<<c.sent<<"\n";
    }
}
