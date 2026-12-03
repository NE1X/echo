#pragma once
// Host test double: byte-accurate file contents, controllable truncated writes.
#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#define FILE_READ "r"
#define FILE_WRITE "w"
namespace fs {
extern int failAfter;
class File {
public:
    File() = default;
    explicit File(std::shared_ptr<std::vector<uint8_t>> bytes):bytes_(bytes){}
    explicit operator bool() const {return bool(bytes_);}
    size_t size() const{return bytes_?bytes_->size():0;}
    size_t read(uint8_t* out,size_t n){if(!bytes_)return 0;n=std::min(n,bytes_->size()-pos_);memcpy(out,bytes_->data()+pos_,n);pos_+=n;return n;}
    size_t write(const uint8_t* in,size_t n){if(!bytes_)return 0;if(failAfter>=0)n=std::min(n,size_t(failAfter));bytes_->assign(in,in+n);return n;}
    void flush(){}
    void close(){bytes_.reset();}
private:
    std::shared_ptr<std::vector<uint8_t>> bytes_;
    size_t pos_=0;
};
class SDFS {
public:
    std::map<std::string,std::shared_ptr<std::vector<uint8_t>>> files;
    bool begin(int,int){return true;}
    bool remove(const char* path){return files.erase(path)>0;}
    File open(const char* path,const char* mode){
        if(mode[0]=='w')files[path]=std::make_shared<std::vector<uint8_t>>();
        return files.count(path)?File(files[path]):File();
    }
};
extern SDFS SD;
}
using namespace fs;
