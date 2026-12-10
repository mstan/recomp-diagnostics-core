#ifndef RECOMP_DIAGNOSTICS_REVIEW_DEV
#error "Developer review capture helper cannot be compiled into player builds"
#endif
#include "recomp_diagnostics/review_server.h"
#include <vector>
#include <fstream>
#include <filesystem>
#include <stdexcept>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <algorithm>
namespace {
void be(std::vector<unsigned char> &v,uint32_t x) {
    v.push_back(x>>24);v.push_back(x>>16);v.push_back(x>>8);v.push_back(x);
}
void chunk(std::vector<unsigned char> &png,const char *type,const std::vector<unsigned char> &data) {
    be(png,uint32_t(data.size()));size_t start=png.size();
    png.insert(png.end(),type,type+4);png.insert(png.end(),data.begin(),data.end());
    uint32_t crc=~0u;for(size_t i=start;i<png.size();++i) {
        crc^=png[i];for(unsigned bit=0;bit<8;++bit)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1)));
    }
    be(png,~crc);
}
}
extern "C" bool recomp_review_write_png_rgba(const char *path,unsigned w,unsigned h,
    const unsigned char *pixels,size_t pitch,char *error,size_t size) {
    if(error&&size)error[0]=0;
    try {
        if(!path||!pixels||!w||!h||w>16384||h>16384||pitch<size_t(w)*4 ||
           (size_t(w)*4+1)*h>64u*1024u*1024u)throw std::runtime_error("invalid or oversized review capture");
        std::vector<unsigned char> raw;raw.reserve((size_t(w)*4+1)*h);
        uint32_t a=1,b=0;
        auto add=[&](unsigned char value){raw.push_back(value);a=(a+value)%65521;b=(b+a)%65521;};
        for(unsigned y=0;y<h;++y) {add(0);for(size_t x=0;x<size_t(w)*4;++x)add(pixels[y*pitch+x]);}
        std::vector<unsigned char> z{0x78,0x01}; // zlib stored blocks, no codec dependency
        for(size_t pos=0;pos<raw.size();) {
            unsigned n=unsigned(std::min<size_t>(65535,raw.size()-pos));
            z.push_back(pos+n==raw.size()?1:0);z.push_back(n);z.push_back(n>>8);
            z.push_back((~n)&255);z.push_back(((~n)>>8)&255);
            z.insert(z.end(),raw.begin()+pos,raw.begin()+pos+n);pos+=n;
        }
        be(z,(b<<16)|a);
        std::vector<unsigned char> png{137,80,78,71,13,10,26,10},ihdr;
        be(ihdr,w);be(ihdr,h);ihdr.insert(ihdr.end(),{8,6,0,0,0});
        chunk(png,"IHDR",ihdr);chunk(png,"IDAT",z);chunk(png,"IEND",{});
        std::ofstream out(std::filesystem::u8path(path),std::ios::binary|std::ios::trunc);
        out.write(reinterpret_cast<const char *>(png.data()),png.size());out.close();
        if(!out)throw std::runtime_error("could not write review capture PNG");
        return true;
    } catch(const std::exception &e) {if(error&&size)std::snprintf(error,size,"%s",e.what());return false;}
      catch(...) {if(error&&size)std::snprintf(error,size,"review capture failed");return false;}
}
