#include "input_controller/controller.hpp"
#include <cassert>
using namespace bridge;
struct Recorder:Sink {
    unsigned calls=0;
    bool send(const Report& r) override {
        assert(r.id==1 && r.data[2]==(calls%2?0:30+calls/2));
        ++calls;
        return true;
    }
};
int main() {
    static_assert(input::alphabet(input::Language::Korean).empty());
    assert(!encode(U'ㄱ').first.id);
    input::Editor editor;
    assert(editor.language()==input::Language::Unknown && !editor.accepts(U'ㄱ') && !editor.accepts(U'a'));
    Recorder sink;
    Controller c(sink);
    c.host(1);
    c.setMode(Mode::KeyTest);
    assert(!c.testKey(U'1',0) && c.arm(0));
    assert(!c.testKey(U'ㅎ',1) && !c.testKey(U'a',1));
    for(unsigned i=0;i<6;++i) assert(c.testKey(U'1'+i,i+2));
    c.disable();
    assert(sink.calls==12 && c.selection()==input::Selection::None);
}
