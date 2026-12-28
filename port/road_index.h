#pragma once
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <memory>
#include <new>

namespace road28 {
struct Entry {const char* name; unsigned length,offset,parts;};
static Entry dir[]={
#include "routes30.inc"
};
// The writer appends the complete part tables after the compressed pages.
static unsigned packSize=std::end(dir)[-1].offset+std::end(dir)[-1].parts*12u;

// The directory is in the executable for legacy packs. A fresh PC build
// can preserve every member while changing the compressed page offsets.
// The sidecar stores 3 little-endian words per name, in the same sorted order.
static bool loadIndex(const char* path) {
    std::unique_ptr<std::FILE,decltype(&std::fclose)> file(std::fopen(path,"rb"),std::fclose);
    if(!file)return errno==ENOENT;
    struct Header {std::uint32_t tag,bytes,count;};
    struct Row {std::uint32_t length,offset,parts;};
    static_assert(sizeof(Header)==12 && sizeof(Row)==12);
    Header h;
    if(std::fread(&h,sizeof h,1,file.get())!=1 || h.tag!=0x30335255 ||
       h.count!=std::size(dir))return false;
    std::unique_ptr<Row[]> rows(new(std::nothrow) Row[h.count]);
    if(!rows || std::fread(rows.get(),sizeof(Row),h.count,file.get())!=h.count ||
       std::fgetc(file.get())!=EOF || std::ferror(file.get()))return false;
    std::uint64_t next=rows[0].offset;
    for(unsigned i=0;i<h.count;i++){
        const auto& row=rows[i];
        if(!row.length || row.length>0x7fffffff || !row.parts || row.parts>row.length ||
           row.parts>65535 || !row.offset || row.offset!=next)return false;
        next+=std::uint64_t(row.parts)*12;
    }
    if(next!=h.bytes)return false;
    for(unsigned i=0;i<h.count;i++){
        const auto& row=rows[i];
        dir[i]={dir[i].name,row.length,row.offset,row.parts};
    }
    packSize=h.bytes;
    return true;
}
} // namespace road28
