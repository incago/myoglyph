#include "model_slots.hpp"
#include "fixture.hpp"
#include <cassert>
#include <fstream>
#include <cstdio>
#include <vector>
using namespace bridge;
using namespace bridge::models;
using Bytes=std::vector<uint8_t>;
static Bytes fixtureFile(const char* name) {
    std::ifstream f(name,std::ios::binary);
    assert(f.good());
    return Bytes(std::istreambuf_iterator<char>(f),{});
}
struct Fault:Memory {
    int unreadable=-1;
    bool refuse=false,flip=false;
    Read read(unsigned i,uint8_t* out,unsigned& n) {
        return int(i)==unreadable?Read::Error:Memory::read(i,out,n);
    }
    bool write(unsigned i,const uint8_t* data,unsigned n) {
        if(refuse) return false;
        bool ok=Memory::write(i,data,n);
        if(flip) slots[i].bytes[10]^=1;
        return ok;
    }
};
int main() {
    auto cnn=fixtureFile(".build/fixture/model.g5m");
    auto tcn=fixtureFile(".build/fixture/tcn.g5m");
    auto stroke=fixtureFile(".build/fixture/model.g5s");
    auto check=[](const Portable& model){return model.predict(sample,true).id==expected_id;};
    Fault store;
    Bank bank(false,true);
    auto install=[&](const Bytes& file){return bank.install(store,file.data(),file.size(),check);};
    assert(!bank.restore(store,check) && bank.active<0);
    assert(install(cnn)==Update::Installed && bank.active==0 && bank.generation==1);
    assert(install(cnn)==Update::Unchanged && bank.generation==1);
    Bytes invalid=cnn;
    invalid[5]=0;
    assert(install(invalid)==Update::Invalid);
    invalid=cnn;
    invalid[9]=invalid[8];
    assert(install(invalid)==Update::Invalid && install(stroke)==Update::Invalid);
    assert(bank.active==0 && check(bank.model));
    store.refuse=true;
    assert(install(tcn)==Update::StorageError && bank.active==0);
    store.refuse=false;
    store.flip=true;
    assert(install(tcn)==Update::StorageError && bank.active==0 && bank.damaged==2);
    store.flip=false;
    store.unreadable=1;
    assert(install(tcn)==Update::StorageError && bank.ioError && bank.active==0);
    store.unreadable=-1;
    assert(install(tcn)==Update::Installed && bank.active==1 && bank.generation==2);
    const auto good=store;
    // Every possible truncated prefix, including a missing final checksum byte.
    const unsigned n=store.slots[1].n;
    for(unsigned cut=0;cut<n;cut++) {
        store.slots[1].n=cut;
        assert(bank.restore(store,check) && bank.active==0 && bank.generation==1);
    }
    store=good;
    for(unsigned i=0;i<n;i++) {
        store.slots[1].bytes[i]^=1;
        assert(bank.restore(store,check) && bank.active==0);
        store.slots[1].bytes[i]^=1;
    }
    // Valid CRC and structurally valid, but a previously required label is absent.
    auto& b=store.slots[1];
    std::fill(b.bytes+8+8+24,b.bytes+n-4,0);
    put32(b.bytes+n-4,crc(b.bytes,n-4));
    assert(bank.restore(store,check) && bank.active==0 && bank.damaged==2);
    store=good;
    assert(install(cnn)==Update::Installed && bank.active==0 && bank.generation==3);
    store.slots[0].bytes[4]^=1;
    assert(bank.restore(store,check) && bank.active==1);
    store.slots[1].bytes[10]^=1;
    assert(!bank.restore(store,check) && bank.active<0 && bank.damaged==3);
    assert(!bank.model.accepts(true) && !bank.payload());
    Bank continuous(true,true);
    Memory separate;
    assert(continuous.install(separate,stroke.data(),stroke.size(),FormatCheck{})==Update::Installed);
    assert(continuous.install(separate,cnn.data(),cnn.size(),FormatCheck{})==Update::Invalid);
    assert(continuous.model.accepts(true) && !continuous.model.accepts(false));
    std::printf("PASS  G5M/S isolation, %u truncated prefixes, %u byte faults, inference failure, fallback and no valid slot\n",n,n);
}
