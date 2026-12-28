#pragma once
#include <sys/iosupport.h>
#include <cerrno>
#include <fcntl.h>
#include <new>
#include "nfsu/lz4_block.h"
#include "road_index.h"
namespace road28 {
struct Part {
    unsigned address;
    unsigned short coded,raw,pos,length;
};
static_assert(sizeof(Part)==12);
struct Cache {
    unsigned start=~0u;
    std::vector<unsigned char> data;
};
struct File {
    Handle handle=0;
    unsigned size=0,cursor=0,which=0,base=0;
    std::vector<Part> parts;
    Cache cache[2];
    unsigned latest=0;
    std::vector<unsigned char> code;
    ~File(){if(handle)FSFILE_Close(handle);}
    bool load(unsigned at,void* data,unsigned n){
        u32 got=0;
        return at<=packSize && n<=packSize-at &&
               R_SUCCEEDED(FSFILE_Read(handle,&got,at,data,n)) && got==n;
    }
    bool init(const Entry& e){
        const char path[]="/3ds/UGCareer31/roads30.bin";
        if(R_FAILED(FSUSER_OpenFileDirectly(&handle,ARCHIVE_SDMC,fsMakePath(PATH_EMPTY,""),
                   fsMakePath(PATH_ASCII,path),FS_OPEN_READ,0)))return false;
        u64 length=0;
        if(R_FAILED(FSFILE_GetSize(handle,&length))||length!=packSize)return false;
        size=e.length;
        parts.resize(e.parts);
        if(!load(e.offset,parts.data(),parts.size()*sizeof(Part)))return false;
        unsigned left=size;
        for(auto p:parts){
            if(p.address>=packSize||p.coded>p.raw||p.coded>=packSize-p.address||
               unsigned(p.pos)+p.length>p.raw||p.length>=left)return false;
            left-=1u+p.length;
        }
        return !left;
    }
    const unsigned char* page(const Part& part){
        for(unsigned i=0;i<2;i++){
            if(cache[i].start==part.address && cache[i].data.size()==1u+part.raw){
                latest=i;return cache[i].data.data();
            }
        }
        Cache& slot=cache[latest^1u];
        slot.start=~0u;
        auto& data=slot.data;
        data.resize(1u+part.raw);
        if(part.coded==part.raw){
            if(!load(part.address,data.data(),data.size()))return nullptr;
        }else{
            code.resize(1u+part.coded);
            if(!load(part.address,code.data(),code.size())||!nfsu::expand_lz4_block(code,data))return nullptr;
        }
        slot.start=part.address;latest^=1;return data.data();
    }
    ssize_t copy(char* out,size_t n){
        if(cursor>=size)return 0;
        unsigned remain=std::min<size_t>(n,size-cursor),done=0;
        if(base>cursor){base=0;which=0;}
        while(remain){
            if(which>=parts.size())return -1;
            const auto& p=parts[which];
            unsigned end=base+1+p.length;
            if(end<=cursor){base=end;++which;continue;}
            unsigned take=std::min(remain,end-cursor);
            const auto* buf=page(p);
            if(!buf)return -1;
            std::memcpy(out+done,buf+(p.pos+cursor-base),take);
            cursor+=take;done+=take;remain-=take;
        }
        return done;
    }
};
static const Entry* find(const char* p){
    if(std::strncmp(p,"ug28:",5)==0)p+=5;
    while(*p=='/')++p;
    auto it=std::lower_bound(std::begin(dir),std::end(dir),p,[](const Entry& e,const char* key){
        return std::strcmp(e.name,key)<0;
    });
    return it!=std::end(dir)&&!std::strcmp(it->name,p)?it:nullptr;
}
static File*& file(void* v){return *static_cast<File**>(v);}
static int info(struct stat* st,unsigned n){
    std::memset(st,0,sizeof *st);
    st->st_mode=S_IFREG|0444;st->st_nlink=1;st->st_size=n;st->st_blksize=32768;return 0;
}
static bool mount(){
    static devoptab_t tab{};
    static bool active=false;
    if(active)return true;
    if(!loadIndex("sdmc:/3ds/UGCareer31/routes30.bin"))return false;
    tab.name="ug28";tab.structSize=sizeof(File*);
    tab.open_r=[](struct _reent* r,void* p,const char* name,int flags,int)->int{
        if((flags&O_ACCMODE)!=O_RDONLY||(flags&(O_CREAT|O_TRUNC|O_APPEND))){r->_errno=EROFS;return -1;}
        auto e=find(name);
        if(!e){r->_errno=ENOENT;return -1;}
        file(p)=nullptr;
        try {
            file(p)=new File;
            if(file(p)->init(*e))return 0;
            r->_errno=EIO;
        }catch(...){r->_errno=ENOMEM;}
        delete file(p);file(p)=nullptr;return -1;
    };
    tab.close_r=[](struct _reent*,void* p){delete file(p);file(p)=nullptr;return 0;};
    tab.read_r=[](struct _reent* r,void* p,char* out,size_t n)->ssize_t{
        try{
            auto got=file(p)->copy(out,n);
            if(got<0)r->_errno=EIO;
            return got;
        }catch(...){r->_errno=ENOMEM;return -1;}
    };
    tab.seek_r=[](struct _reent* r,void* p,off_t offset,int way)->off_t{
        File& f=*file(p);
        long long at=way==SEEK_SET?0:way==SEEK_CUR?(long long)f.cursor:way==SEEK_END?(long long)f.size:-1;
        if(at<0||offset< -at||offset>0x7fffffff-at){r->_errno=EINVAL;return -1;}
        f.cursor=unsigned(at+offset);return f.cursor;
    };
    tab.fstat_r=[](struct _reent*,void* p,struct stat* st){return info(st,file(p)->size);};
    tab.stat_r=[](struct _reent* r,const char* path,struct stat* st){
        if(auto e=find(path))return info(st,e->length);
        r->_errno=ENOENT;return -1;
    };
    active=AddDevice(&tab)>=0;
    return active;
}
}
