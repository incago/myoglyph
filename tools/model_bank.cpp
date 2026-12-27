// Local Mac/Linux storage. Each named bank belongs to one writer and source.
#include "inference_engine/model_bank.hpp"
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <string>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
using namespace bridge::models;

static Read readFile(const char* path,uint8_t* bytes,unsigned& n) {
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
    if(fd<0) return errno==ENOENT?Read::Empty:Read::Error;
    struct stat s{};
    Read state=Read::Error;
    if(!fstat(fd,&s) && S_ISREG(s.st_mode)) {
        if(s.st_size<=0 || s.st_size>off_t(capacity)) state=Read::Damaged;
        else if(read(fd,bytes,s.st_size)==s.st_size) {
            n=unsigned(s.st_size);
            state=Read::Data;
        }
    }
    close(fd);
    return state;
}
static bool save(int fd,const uint8_t* data,unsigned n) {
    if(fd<0) return false;
    const bool ok=write(fd,data,n)==ssize_t(n) && fsync(fd)==0;
    return close(fd)==0 && ok;
}
struct Files {
    std::string root;
    int dir;
    std::string slot(unsigned i) const { return root+(i?"/B.bin":"/A.bin"); }
    Read read(unsigned i,uint8_t* out,unsigned& n) { return readFile(slot(i).c_str(),out,n); }
    bool write(unsigned i,const uint8_t* data,unsigned n) {
        std::string temp=root+"/pending.XXXXXX";
        int fd=mkstemp(temp.data());
        if(fd<0) return false;
        if(!save(fd,data,n) || rename(temp.c_str(),slot(i).c_str())) {
            unlink(temp.c_str());
            return false;
        }
        return fsync(dir)==0;
    }
};

int main(int argc,char** argv) {
    if(argc!=6 && argc!=7) return 2;
    std::string writer=argv[2],kind=argv[3],source=argv[4],op=argv[5];
    if(writer.empty() || writer.size()>48 ||
       writer.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos ||
       (kind!="g5m" && kind!="g5s") || (source!="mock" && source!="real") ||
       !(argc==6?op=="status":(op=="install" || op=="export"))) return 2;
    const auto path=std::string(argv[1])+"/"+writer+"."+kind+"."+source;
    if(mkdir(path.c_str(),0700) && errno!=EEXIST) return 3;
    Files store{path,open(path.c_str(),O_DIRECTORY|O_RDONLY|O_NOFOLLOW)};
    if(store.dir<0 || flock(store.dir,LOCK_EX|LOCK_NB)) return 3;
    Bank bank(kind=="g5s",source=="mock");
    int rc=0;
    if(op=="install") {
        unsigned size=0;
        uint8_t input[capacity];
        if(readFile(argv[6],input,size)!=Read::Data) return 4;
        const auto result=bank.install(store,input,size,FormatCheck{});
        if(result==Update::Invalid) { std::fputs("Rejected incompatible model\n",stderr); rc=4; }
        if(result==Update::StorageError) rc=3;
    } else bank.restore(store,FormatCheck{});
    if(bank.ioError) rc=3;
    std::printf("active=%s generation=%u damaged=%u bytes=%u\n",
        bank.active<0?"none":bank.active?"B":"A",unsigned(bank.generation),bank.damaged,bank.length);
    if(!rc && bank.active<0) rc=5;
    if(!rc && op=="export" &&
       !save(open(argv[6],O_WRONLY|O_CREAT|O_EXCL,0600),bank.payload(),bank.length)) rc=6;
    close(store.dir);
    return rc;
}
